#include "../nfc_app_i.h"

static void module_selected(void* context, uint32_t index) {
    NfcApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void nfc_scene_module_on_enter(void* context) {
    NfcApp* app = context;
    submenu_set_header(app->submenu, "NFC Module");
    for(unsigned i = 0; i < NfcModuleCount; ++i)
        submenu_add_item(app->submenu, nfc_app_module_name(i), i, module_selected, app);
    submenu_set_selected_item(app->submenu, app->module);
    view_dispatcher_switch_to_view(app->view_dispatcher, NfcViewMenu);
}

bool nfc_scene_module_on_event(void* context, SceneManagerEvent event) {
    NfcApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event >= NfcModuleCount) return false;
    if(nfc_app_select_module(app, event.event)) {
        scene_manager_previous_scene(app->scene_manager);
    } else {
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_text(message, "Could not save module", 64, 30, AlignCenter, AlignCenter);
        dialog_message_show(app->dialogs, message);
        dialog_message_free(message);
    }
    return true;
}

void nfc_scene_module_on_exit(void* context) {
    NfcApp* app = context;
    submenu_reset(app->submenu);
}
