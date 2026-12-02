/**
 * @file chameleon.c
 * @brief Bluedroid GATT-client transport + ChameleonUltra NUS protocol.
 *
 * Structure mirrors applications/main/ble_spam/ble_walk_hal.c (proven
 * Bluedroid GATTC pattern: stop BT service → controller/bluedroid init in
 * BLE mode → GAP scan → GATTC open → service/char discovery), extended with
 * notification subscription (CCCD) and the ChameleonUltra frame protocol.
 */
#include "chameleon.h"
#include "chameleon_protocol.h"

#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <esp_gattc_api.h>
#include <esp_gatt_common_api.h>
#include <esp_log.h>
#include <furi.h>
#include <btshim.h>
#include <string.h>

#define TAG               "Chameleon"
#define CHAM_GATTC_APP_ID 0x43
#define CHAM_DEV_NAME     "ChameleonUltra"

/* Nordic UART Service UUIDs, stored little-endian (Bluedroid uuid128 order):
 * 6E400001-B5A3-F393-E0A9-E50E24DCCA9E (service), -0002 TX(write), -0003 RX(notify) */
static const uint8_t NUS_SVC[16] =
    {0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0,
     0x93, 0xF3, 0xA3, 0xB5, 0x01, 0x00, 0x40, 0x6E};
static const uint8_t NUS_TX[16] =
    {0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0,
     0x93, 0xF3, 0xA3, 0xB5, 0x02, 0x00, 0x40, 0x6E};
static const uint8_t NUS_RX[16] =
    {0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0,
     0x93, 0xF3, 0xA3, 0xB5, 0x03, 0x00, 0x40, 0x6E};
static const uint16_t CCCD_UUID = 0x2902;

/* HF14A_RAW option bits: b7 activateRfField, b6 waitResponse, b5 appendCrc,
 * b4 autoSelect, b3 keepRfField, b2 checkResponseCrc. Default = a normal
 * ISO14443-3A exchange with auto-anticollision and CRC handling. */
#define CHAMELEON_RAW_OPT_DEFAULT 0xf4

static esp_gatt_if_t s_gattc_if = ESP_GATT_IF_NONE;
static uint16_t s_conn_id = 0;
static volatile bool s_connected = false;
static volatile bool s_protocol_ready = false;
static bool s_hal_started = false;
/* True if BT was disabled in settings when we connected: we force-started the
 * stack so the ESP controller gets initialized, and must disable it again on
 * disconnect to honor the user's setting. */
static bool s_bt_was_disabled = false;

static volatile bool s_scanning = false;
static volatile bool s_dev_found = false;
static esp_bd_addr_t s_dev_addr;
static esp_ble_addr_type_t s_dev_addr_type;

#define CHAM_MAX_SVC 24
typedef struct {
    esp_bt_uuid_t uuid;
    uint16_t start;
    uint16_t end;
} ChamSvc;
static ChamSvc s_svcs[CHAM_MAX_SVC];
static volatile uint16_t s_svc_count = 0;

static volatile bool s_search_done = false;
static uint16_t s_svc_start = 0;
static uint16_t s_svc_end = 0;
static uint16_t s_write_handle = 0;
static uint16_t s_notify_handle = 0;
static volatile bool s_notify_registered = false;
static volatile bool s_cccd_written = false;
static uint16_t s_cccd_handle;
static volatile bool s_cccd_failed, s_write_failed, s_write_completed;
static esp_gatt_write_type_t s_write_type = ESP_GATT_WRITE_TYPE_RSP;
static volatile uint16_t s_mtu = 23;
static FuriMutex* s_command_mutex;
static FuriMessageQueue* s_responses;
static const char* volatile s_last_error;

/* RX frame reassembly + last parsed response (commands are serialized) */
static ChameleonParser s_parser;

static bool uuid_is(const esp_bt_uuid_t* u, const uint8_t ref[16]) {
    if(u->len != ESP_UUID_LEN_128) return false;
    if(memcmp(u->uuid.uuid128, ref, 16) == 0) return true;
    /* Be byte-order tolerant: also accept the reversed representation */
    for(int i = 0; i < 16; i++)
        if(u->uuid.uuid128[i] != ref[15 - i]) return false;
    return true;
}

static void uuid_log(const char* tag, const esp_bt_uuid_t* u) {
    if(u->len == ESP_UUID_LEN_16) {
        ESP_LOGD(TAG, "%s uuid16=%04X", tag, u->uuid.uuid16);
    } else if(u->len == ESP_UUID_LEN_128) {
        const uint8_t* b = u->uuid.uuid128;
        ESP_LOGD(
            TAG,
            "%s uuid128=%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X",
            tag, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10],
            b[11], b[12], b[13], b[14], b[15]);
    } else {
        ESP_LOGD(TAG, "%s uuid len=%d", tag, u->len);
    }
}

const char* chameleon_get_last_error(void) { return s_last_error; }

/* ---------------------------------------------------------------- GAP ---- */

static void cham_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
    switch(event) {
    case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:
        if(param->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS)
            esp_ble_gap_start_scanning(0);
        break;
    case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:
        s_scanning = (param->scan_start_cmpl.status == ESP_BT_STATUS_SUCCESS);
        break;
    case ESP_GAP_BLE_SCAN_RESULT_EVT:
        if(param->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT && !s_dev_found) {
            char name[33] = "";
            for(int pass = 0; pass < 2 && name[0] == '\0'; pass++) {
                uint8_t* adv;
                uint8_t adv_len;
                if(pass == 0) {
                    adv = param->scan_rst.ble_adv;
                    adv_len = param->scan_rst.adv_data_len;
                } else {
                    adv = param->scan_rst.ble_adv + param->scan_rst.adv_data_len;
                    adv_len = param->scan_rst.scan_rsp_len;
                }
                uint8_t pos = 0;
                while(pos < adv_len) {
                    uint8_t len = adv[pos];
                    if(len == 0 || pos + len >= adv_len) break;
                    uint8_t type = adv[pos + 1];
                    if(type == 0x09 || type == 0x08) {
                        uint8_t nl = len - 1;
                        if(nl > 32) nl = 32;
                        memcpy(name, &adv[pos + 2], nl);
                        name[nl] = '\0';
                        break;
                    }
                    pos += len + 1;
                }
            }
            if(strcmp(name, CHAM_DEV_NAME) == 0) {
                memcpy(s_dev_addr, param->scan_rst.bda, 6);
                s_dev_addr_type = param->scan_rst.ble_addr_type;
                s_dev_found = true;
                esp_ble_gap_stop_scanning();
            }
        }
        break;
    case ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT:
        s_scanning = false;
        break;
    default:
        break;
    }
}

/* --------------------------------------------------------------- GATTC --- */

static void cham_gattc_cb(
    esp_gattc_cb_event_t event,
    esp_gatt_if_t gattc_if,
    esp_ble_gattc_cb_param_t* param) {
    switch(event) {
    case ESP_GATTC_REG_EVT:
        if(param->reg.status == ESP_GATT_OK) s_gattc_if = gattc_if;
        break;
    case ESP_GATTC_OPEN_EVT:
        if(param->open.status == ESP_GATT_OK) {
            s_conn_id = param->open.conn_id;
            s_connected = true;
            esp_ble_gattc_send_mtu_req(gattc_if, s_conn_id);
        } else {
            s_connected = false;
        }
        break;
    case ESP_GATTC_CFG_MTU_EVT:
        ESP_LOGD(TAG, "MTU=%d", param->cfg_mtu.mtu);
        if(param->cfg_mtu.status == ESP_GATT_OK && param->cfg_mtu.mtu >= 23)
            s_mtu = param->cfg_mtu.mtu;
        break;
    case ESP_GATTC_SEARCH_RES_EVT:
        uuid_log("SVC", &param->search_res.srvc_id.uuid);
        if(s_svc_count < CHAM_MAX_SVC) {
            ChamSvc* s = &s_svcs[s_svc_count];
            memcpy(&s->uuid, &param->search_res.srvc_id.uuid, sizeof(esp_bt_uuid_t));
            s->start = param->search_res.start_handle;
            s->end = param->search_res.end_handle;
            s_svc_count++;
        }
        if(uuid_is(&param->search_res.srvc_id.uuid, NUS_SVC)) {
            s_svc_start = param->search_res.start_handle;
            s_svc_end = param->search_res.end_handle;
        }
        break;
    case ESP_GATTC_SEARCH_CMPL_EVT:
        ESP_LOGD(TAG, "search complete: %u services", s_svc_count);
        s_search_done = true;
        break;
    case ESP_GATTC_REG_FOR_NOTIFY_EVT:
        ESP_LOGD(TAG, "reg_for_notify status=%d", param->reg_for_notify.status);
        if(param->reg_for_notify.status == ESP_GATT_OK) s_notify_registered = true;
        break;
    case ESP_GATTC_WRITE_DESCR_EVT:
        ESP_LOGD(TAG, "write_descr status=%d", param->write.status);
        if(param->write.handle == s_cccd_handle) {
            s_cccd_written = param->write.status == ESP_GATT_OK;
            s_cccd_failed = !s_cccd_written;
            if(s_cccd_failed) s_last_error = "BLE subscription failed";
            if(param->write.status == ESP_GATT_INSUF_AUTHENTICATION ||
               param->write.status == ESP_GATT_INSUF_ENCRYPTION)
                s_last_error = "BLE pairing required";
        }
        break;
    case ESP_GATTC_WRITE_CHAR_EVT:
        if(param->write.handle == s_write_handle) {
            s_write_completed = true;
            if(param->write.status != ESP_GATT_OK) {
                s_write_failed = true;
                s_last_error = "BLE write rejected";
            }
        }
        break;
    case ESP_GATTC_NOTIFY_EVT:
        ESP_LOGD(TAG, "NOTIFY len=%u h=%u", param->notify.value_len, param->notify.handle);
        if(s_connected && param->notify.handle == s_notify_handle && s_responses) {
            ChameleonResp response;
            for(size_t i = 0; i < param->notify.value_len; ++i) {
                if(chameleon_protocol_feed(&s_parser, param->notify.value[i], &response))
                    furi_message_queue_put(s_responses, &response, 0);
            }
        }
        break;
    case ESP_GATTC_DISCONNECT_EVT:
        s_connected = false;
        s_protocol_ready = false;
        if(!s_last_error) s_last_error = "Disconnected";
        break;
    default:
        break;
    }
}

/* --------------------------------------------------- HAL start / stop ---- */

static bool cham_hal_start(void) {
    if(s_hal_started) return true;
    if(!s_command_mutex) s_command_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!s_responses) s_responses = furi_message_queue_alloc(4, sizeof(ChameleonResp));

    Bt* bt = furi_record_open(RECORD_BT);
    /* If BT is disabled in settings the radio stack was never started, so the
     * ESP BT controller is uninitialized. Bring it up through the normal
     * service path first (ble_serial does esp_bt_controller_init); otherwise
     * the controller takeover below dereferences an uninitialized controller
     * and crashes. */
    s_bt_was_disabled = !bt_is_enabled(bt);
    if(s_bt_was_disabled) {
        ESP_LOGI(TAG, "BT disabled in settings, force-starting stack first");
        bt_start_stack(bt);
        furi_delay_ms(300);
    }
    bt_stop_stack(bt);
    furi_record_close(RECORD_BT);
    furi_delay_ms(100);

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_bt_controller_init(&bt_cfg);
    if(err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;
    err = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if(err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;

    esp_bluedroid_config_t bd_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    err = esp_bluedroid_init_with_cfg(&bd_cfg);
    if(err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;
    err = esp_bluedroid_enable();
    if(err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;

    s_gattc_if = ESP_GATT_IF_NONE;
    s_connected = false;

    if(esp_ble_gap_register_callback(cham_gap_cb) != ESP_OK) return false;
    if(esp_ble_gattc_register_callback(cham_gattc_cb) != ESP_OK) return false;
    if(esp_ble_gattc_app_register(CHAM_GATTC_APP_ID) != ESP_OK) return false;

    for(int i = 0; i < 40 && s_gattc_if == ESP_GATT_IF_NONE; i++) furi_delay_ms(50);
    if(s_gattc_if == ESP_GATT_IF_NONE) return false;

    esp_ble_gatt_set_local_mtu(247);
    s_hal_started = true;
    return true;
}

static void cham_hal_stop(void) {
    if(s_connected) {
        esp_ble_gattc_close(s_gattc_if, s_conn_id);
        furi_delay_ms(100);
    }
    if(s_scanning) {
        esp_ble_gap_stop_scanning();
        furi_delay_ms(50);
    }
    if(s_gattc_if != ESP_GATT_IF_NONE) {
        esp_ble_gattc_app_unregister(s_gattc_if);
        furi_delay_ms(50);
    }
    if(esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_UNINITIALIZED) {
        esp_bluedroid_disable();
        furi_delay_ms(50);
        esp_bluedroid_deinit();
        furi_delay_ms(50);
    }
    if(esp_bt_controller_get_status() != ESP_BT_CONTROLLER_STATUS_IDLE) {
        esp_bt_controller_disable();
        furi_delay_ms(50);
    }
    if(esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE) {
        esp_bt_controller_deinit();
        furi_delay_ms(50);
    }

    Bt* bt = furi_record_open(RECORD_BT);
    bt_start_stack(bt);
    if(s_bt_was_disabled) {
        /* BT was off in settings before we connected — put it back off so we
         * don't leave the device advertising against the user's choice. */
        furi_delay_ms(200);
        bt_stop_stack(bt);
        s_bt_was_disabled = false;
    }
    furi_record_close(RECORD_BT);

    s_gattc_if = ESP_GATT_IF_NONE;
    s_hal_started = false;
    s_protocol_ready = false;
}

/* ----------------------------------------------------- public API -------- */

bool chameleon_connect(volatile bool* abort_flag) {
    if(chameleon_is_connected()) return true;
    s_last_error = NULL;
    if(!cham_hal_start()) {
        ESP_LOGE(TAG, "HAL start failed");
        cham_hal_stop();
        return false;
    }

    /* Scan for the device by name */
    s_dev_found = false;
    s_connected = false;
    s_search_done = false;
    s_notify_registered = false;
    s_cccd_written = false;
    s_svc_start = s_svc_end = s_write_handle = s_notify_handle = 0;
    s_svc_count = 0;
    s_parser.length = 0;
    s_protocol_ready = false;
    s_cccd_failed = s_write_failed = false;
    s_mtu = 23;

    esp_ble_scan_params_t sp = {
        .scan_type = BLE_SCAN_TYPE_ACTIVE,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL,
        .scan_interval = 0x50,
        .scan_window = 0x30,
    };
    esp_ble_gap_set_scan_params(&sp); /* scan starts in GAP cb */

    for(int i = 0; i < 300 && !s_dev_found; i++) { /* up to ~15 s */
        if(abort_flag && *abort_flag) {
            esp_ble_gap_stop_scanning();
            cham_hal_stop();
            return false;
        }
        furi_delay_ms(50);
    }
    if(!s_dev_found) {
        ESP_LOGW(TAG, "device not found");
        cham_hal_stop();
        return false;
    }
    esp_ble_gap_stop_scanning();
    furi_delay_ms(100);

    /* Connect */
    if(esp_ble_gattc_open(s_gattc_if, s_dev_addr, s_dev_addr_type, true) != ESP_OK) {
        cham_hal_stop();
        return false;
    }
    for(int i = 0; i < 100 && !s_connected; i++) {
        if(abort_flag && *abort_flag) {
            esp_ble_gattc_close(s_gattc_if, 0);
            cham_hal_stop();
            return false;
        }
        furi_delay_ms(50);
    }
    if(!s_connected) {
        ESP_LOGW(TAG, "connect timeout");
        cham_hal_stop();
        return false;
    }

    /* Discover ALL services (NULL filter — the proven ble_walk pattern; a
     * 128-bit UUID filter is unreliable across the Bluedroid cache), then
     * match the NUS service from the collected list. */
    s_search_done = false;
    s_svc_count = 0;
    esp_ble_gattc_search_service(s_gattc_if, s_conn_id, NULL);
    for(int i = 0; i < 150 && !s_search_done; i++) furi_delay_ms(20);
    if(!s_search_done) {
        ESP_LOGW(TAG, "service discovery timeout");
        cham_hal_stop();
        return false;
    }
    for(int i = 0; i < s_svc_count; i++) {
        if(uuid_is(&s_svcs[i].uuid, NUS_SVC)) {
            s_svc_start = s_svcs[i].start;
            s_svc_end = s_svcs[i].end;
            break;
        }
    }
    if(s_svc_start == 0) {
        ESP_LOGW(TAG, "NUS service not among %u services", s_svc_count);
        cham_hal_stop();
        return false;
    }
    ESP_LOGD(TAG, "NUS svc handles %u..%u", s_svc_start, s_svc_end);

    /* Find TX (write) + RX (notify) characteristic handles */
    uint16_t count = 16;
    esp_gattc_char_elem_t chars[16];
    if(esp_ble_gattc_get_all_char(
           s_gattc_if, s_conn_id, s_svc_start, s_svc_end, chars, &count, 0) != ESP_GATT_OK) {
        cham_hal_stop();
        return false;
    }
    for(int i = 0; i < count; i++) {
        uuid_log("CHR", &chars[i].uuid);
        if(uuid_is(&chars[i].uuid, NUS_TX)) {
            s_write_handle = chars[i].char_handle;
            s_write_type = (chars[i].properties & ESP_GATT_CHAR_PROP_BIT_WRITE) ?
                ESP_GATT_WRITE_TYPE_RSP : ESP_GATT_WRITE_TYPE_NO_RSP;
        }
        else if(uuid_is(&chars[i].uuid, NUS_RX))
            s_notify_handle = chars[i].char_handle;
    }
    if(s_write_handle == 0 || s_notify_handle == 0) {
        ESP_LOGW(TAG, "NUS chars missing (w=%u n=%u)", s_write_handle, s_notify_handle);
        cham_hal_stop();
        return false;
    }

    /* Subscribe to notifications: register + write CCCD = 0x0001 */
    s_notify_registered = false;
    esp_ble_gattc_register_for_notify(s_gattc_if, s_dev_addr, s_notify_handle);
    for(int i = 0; i < 100 && !s_notify_registered; i++) furi_delay_ms(20);
    if(!s_notify_registered) {
        ESP_LOGW(TAG, "register_for_notify failed");
        cham_hal_stop();
        return false;
    }

    esp_bt_uuid_t cccd = {.len = ESP_UUID_LEN_16, .uuid.uuid16 = CCCD_UUID};
    esp_gattc_descr_elem_t descr;
    uint16_t dcount = 1;
    esp_gatt_status_t ds = esp_ble_gattc_get_descr_by_char_handle(
        s_gattc_if, s_conn_id, s_notify_handle, cccd, &descr, &dcount);
    if(ds == ESP_GATT_OK && dcount > 0) {
        uint8_t v[2] = {0x01, 0x00};
        s_cccd_written = false;
        s_cccd_handle = descr.handle;
        esp_err_t subscribe = esp_ble_gattc_write_char_descr(
            s_gattc_if, s_conn_id, descr.handle, sizeof(v), v,
            ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE);
        if(subscribe != ESP_OK) s_cccd_failed = true;
        for(int i = 0; i < 60 && !s_cccd_written && !s_cccd_failed; i++) furi_delay_ms(20);
        ESP_LOGD(
            TAG, "CCCD handle=%u written=%d", descr.handle, (int)s_cccd_written);
    } else {
        ESP_LOGW(TAG, "CCCD descr not found (ds=%d dcount=%u)", ds, dcount);
    }
    if(!s_cccd_written) {
        if(!s_last_error) s_last_error = "BLE subscription failed";
        cham_hal_stop();
        return false;
    }
    uint8_t major, minor;
    if(!chameleon_get_app_version(&major, &minor)) {
        if(!s_last_error) s_last_error = "Protocol handshake failed";
        cham_hal_stop();
        return false;
    }
    s_protocol_ready = true;
    ESP_LOGD(TAG, "connected & subscribed");
    return true;
}

void chameleon_disconnect(void) {
    if(!s_hal_started) return;
    cham_hal_stop();
    s_connected = false;
}

bool chameleon_is_connected(void) {
    return s_connected && s_protocol_ready;
}

bool chameleon_cmd(
    uint16_t cmd,
    const uint8_t* data,
    uint16_t len,
    ChameleonResp* out,
    uint32_t timeout_ms) {
    if(!s_connected || !s_cccd_written || !s_write_handle || !s_command_mutex || !s_responses) {
        s_last_error = "Not connected";
        return false;
    }
    uint8_t frame[CHAMELEON_RESP_DATA_MAX + 10];
    size_t frame_len = chameleon_protocol_encode(cmd, data, len, frame, sizeof(frame));
    if(!frame_len) return false;
    if(furi_mutex_acquire(s_command_mutex, furi_ms_to_ticks(timeout_ms)) != FuriStatusOk) {
        s_last_error = "Reader busy"; return false;
    }
    s_last_error = NULL;
    s_write_failed = false;
    ChameleonResp response;
    while(furi_message_queue_get(s_responses, &response, 0) == FuriStatusOk) {}
    bool success = false;
    size_t chunk_max = s_mtu - 3;
    for(size_t offset = 0; offset < frame_len;) {
        size_t chunk = MIN(frame_len - offset, chunk_max);
        s_write_completed = false;
        esp_err_t err = esp_ble_gattc_write_char(s_gattc_if, s_conn_id, s_write_handle,
            chunk, frame + offset, s_write_type, ESP_GATT_AUTH_REQ_NONE);
        if(err != ESP_OK) { s_last_error = "BLE write failed"; goto done; }
        if(s_write_type == ESP_GATT_WRITE_TYPE_RSP) {
            uint32_t write_start = furi_get_tick();
            while(s_connected && !s_write_completed && !s_write_failed &&
                  furi_get_tick() - write_start < furi_ms_to_ticks(timeout_ms)) furi_delay_ms(5);
            if(!s_connected || !s_write_completed || s_write_failed) {
                if(!s_last_error) s_last_error = "BLE write timeout";
                goto done;
            }
        }
        offset += chunk;
        if(offset < frame_len && s_write_type == ESP_GATT_WRITE_TYPE_NO_RSP) furi_delay_ms(20);
    }
    uint32_t start = furi_get_tick();
    uint32_t deadline = furi_ms_to_ticks(timeout_ms);
    while(s_connected && !s_write_failed && furi_get_tick() - start < deadline) {
        uint32_t remaining = deadline - (furi_get_tick() - start);
        if(furi_message_queue_get(s_responses, &response, MIN(remaining, furi_ms_to_ticks(100))) != FuriStatusOk)
            continue;
        if(response.command != cmd) continue;
        if(out) *out = response;
        success = true;
        break;
    }
    if(!success && !s_last_error) s_last_error = "Command timeout";
done:
    furi_mutex_release(s_command_mutex);
    return success;
}

bool chameleon_mf1_write_block(
    uint8_t block,
    uint8_t key_type,
    const uint8_t key[6],
    const uint8_t data16[16]) {
    uint8_t payload[2 + 6 + 16];
    payload[0] = key_type; /* 0x60 = key A, 0x61 = key B */
    payload[1] = block;
    memcpy(&payload[2], key, 6);
    memcpy(&payload[8], data16, 16);

    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdMf1WriteOneBlock, payload, sizeof(payload), &r, 1500))
        return false;
    return r.status == CHAMELEON_STATUS_HF_TAG_OK;
}

bool chameleon_mfu_write_page(uint8_t page, const uint8_t data4[4]) {
    /* HF14A_RAW WRITE (0xA2 page d0 d1 d2 d3); the card answers a 4-bit ACK,
     * so accept HF_TAG_OK regardless of returned data length. */
    uint8_t frame[6] = {0xA2, page, data4[0], data4[1], data4[2], data4[3]};
    uint8_t payload[5 + sizeof(frame)];
    payload[0] = CHAMELEON_RAW_OPT_DEFAULT;
    payload[1] = 0x00;
    payload[2] = 200;
    payload[3] = 0x00;
    payload[4] = (uint8_t)(sizeof(frame) * 8);
    memcpy(&payload[5], frame, sizeof(frame));

    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdHf14aRaw, payload, sizeof(payload), &r, 1500))
        return false;
    return r.status == CHAMELEON_STATUS_HF_TAG_OK;
}

static bool chameleon_cmd_ok(uint16_t cmd, const uint8_t* d, uint16_t n) {
    ChameleonResp r;
    if(!chameleon_cmd(cmd, d, n, &r, 1500)) return false;
    return r.status == CHAMELEON_STATUS_SUCCESS;
}

bool chameleon_slot_select(uint8_t slot, uint16_t tag_type) {
    if(slot < 1 || slot > 8) return false;
    uint8_t s = slot - 1;

    uint8_t en[3] = {s, 0x02 /* HF */, 0x01};
    if(!chameleon_cmd_ok(ChameleonCmdSetSlotEnable, en, sizeof(en))) return false;

    uint8_t act[1] = {s};
    if(!chameleon_cmd_ok(ChameleonCmdSetActiveSlot, act, sizeof(act))) return false;

    uint8_t ty[3] = {s, (uint8_t)(tag_type >> 8), (uint8_t)(tag_type & 0xFF)};
    if(!chameleon_cmd_ok(ChameleonCmdSetSlotTagType, ty, sizeof(ty))) return false;

    /* Initialise the slot to defaults for this tag type — required before
     * loading emulation data, otherwise the emulated card stays inert. */
    if(!chameleon_cmd_ok(ChameleonCmdSetSlotDataDefault, ty, sizeof(ty))) return false;

    return true;
}

bool chameleon_slot_config_save(void) {
    return chameleon_cmd_ok(ChameleonCmdSlotDataConfigSave, NULL, 0);
}

bool chameleon_mf1_eload(uint8_t start_block, const uint8_t* data, uint16_t nblocks) {
    /* Keep each BLE write well under the ATT MTU: 8 blocks (128 B) per chunk */
    const uint16_t chunk_blocks = 8;
    uint8_t buf[1 + chunk_blocks * 16];
    for(uint16_t b = 0; b < nblocks; b += chunk_blocks) {
        uint16_t cnt = (nblocks - b < chunk_blocks) ? (nblocks - b) : chunk_blocks;
        buf[0] = (uint8_t)(start_block + b);
        memcpy(&buf[1], &data[(size_t)b * 16], (size_t)cnt * 16);
        if(!chameleon_cmd_ok(ChameleonCmdMf1WriteEmuBlockData, buf, 1 + cnt * 16))
            return false;
    }
    return true;
}

bool chameleon_mfu_eload(uint8_t start_page, const uint8_t* data, uint16_t npages) {
    /* MF0_NTAG_WRITE_EMU_PAGE_DATA payload is [page_start, page_count, data]
     * (unlike MF1_WRITE_EMU_BLOCK_DATA which is just [block, data]). Omitting
     * the count byte shifts all pages by one and the clone reads back wrong. */
    const uint16_t chunk_pages = 30; /* 2 + 120 B */
    uint8_t buf[2 + chunk_pages * 4];
    for(uint16_t p = 0; p < npages; p += chunk_pages) {
        uint16_t cnt = (npages - p < chunk_pages) ? (npages - p) : chunk_pages;
        buf[0] = (uint8_t)(start_page + p);
        buf[1] = (uint8_t)cnt;
        memcpy(&buf[2], &data[(size_t)p * 4], (size_t)cnt * 4);
        if(!chameleon_cmd_ok(ChameleonCmdMf0NtagWriteEmuPageData, buf, 2 + cnt * 4))
            return false;
    }
    return true;
}

bool chameleon_set_anticoll(
    const uint8_t* uid,
    uint8_t uid_len,
    const uint8_t atqa[2],
    uint8_t sak) {
    if(uid_len != 4 && uid_len != 7) return false;
    uint8_t p[1 + 10 + 4];
    uint8_t i = 0;
    p[i++] = uid_len;
    memcpy(&p[i], uid, uid_len);
    i += uid_len;
    /* Match scan replies and Flipper data: ATQA bytes remain in wire order. */
    p[i++] = atqa[0];
    p[i++] = atqa[1];
    p[i++] = sak;
    p[i++] = 0x00; /* ATS length */
    return chameleon_cmd_ok(ChameleonCmdHf14aSetAntiCollData, p, i);
}

bool chameleon_get_app_version(uint8_t* major, uint8_t* minor) {
    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdGetAppVersion, NULL, 0, &r, 1000)) return false;
    if(r.status != CHAMELEON_STATUS_SUCCESS || r.data_len < 2) return false;
    if(major) *major = r.data[0];
    if(minor) *minor = r.data[1];
    return true;
}

bool chameleon_get_battery(uint16_t* millivolt, uint8_t* percent) {
    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdGetBatteryInfo, NULL, 0, &r, 1000)) return false;
    if(r.status != CHAMELEON_STATUS_SUCCESS || r.data_len < 3) return false;
    if(millivolt) *millivolt = ((uint16_t)r.data[0] << 8) | r.data[1];
    if(percent) *percent = r.data[2];
    return true;
}

bool chameleon_set_device_mode(uint8_t mode) {
    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdChangeMode, &mode, 1, &r, 1000)) return false;
    if(r.status != CHAMELEON_STATUS_SUCCESS) { s_last_error = "Reader mode failed"; return false; }
    return true;
}

bool chameleon_hf14a_scan(uint8_t* uid, uint8_t* uid_len, uint8_t atqa[2], uint8_t* sak) {
    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdHf14aScan, NULL, 0, &r, 1000)) return false;
    if(r.status != CHAMELEON_STATUS_HF_TAG_OK) {
        if(r.status != 0x01) s_last_error = "NFC scan failed";
        return false;
    }
    ChameleonTag tag;
    if(!chameleon_protocol_tag(r.data, r.data_len, &tag)) {
        s_last_error = "Invalid scan response"; return false;
    }
    if(uid) memcpy(uid, tag.uid, tag.uid_len);
    if(uid_len) *uid_len = tag.uid_len;
    if(atqa) memcpy(atqa, tag.atqa, 2);
    if(sak) *sak = tag.sak;
    return true;
}

bool chameleon_mf1_read_block(
    uint8_t block,
    uint8_t key_type,
    const uint8_t key[6],
    uint8_t out16[16]) {
    uint8_t payload[8];
    payload[0] = key_type; /* 0x60 = key A, 0x61 = key B */
    payload[1] = block;
    memcpy(&payload[2], key, 6);

    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdMf1ReadOneBlock, payload, sizeof(payload), &r, 1200))
        return false;
    if(r.status != CHAMELEON_STATUS_HF_TAG_OK || r.data_len < 16) return false;
    memcpy(out16, r.data, 16);
    return true;
}

bool chameleon_hf14a_raw(
    const uint8_t* data,
    uint8_t len,
    uint8_t* out,
    uint16_t out_cap,
    uint16_t* out_len) {
    if(len == 0 || len > 240) return false;

    uint8_t payload[5 + 240];
    size_t payload_len = chameleon_protocol_raw(data, len, payload);
    if(!payload_len) return false;

    ChameleonResp r;
    if(!chameleon_cmd(ChameleonCmdHf14aRaw, payload, payload_len, &r, 1200)) return false;
    if(r.status != CHAMELEON_STATUS_HF_TAG_OK || r.data_len == 0) return false;
    uint16_t n = r.data_len;
    if(n > out_cap) n = out_cap;
    memcpy(out, r.data, n);
    if(out_len) *out_len = n;
    return true;
}
