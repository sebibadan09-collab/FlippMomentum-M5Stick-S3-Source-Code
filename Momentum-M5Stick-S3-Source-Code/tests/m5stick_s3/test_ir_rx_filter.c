#include <assert.h>
#include <stdio.h>
#include <infrared_rx_filter.h>
#include <boards/board.h>

int main(void) {
    /* Actual spurious 107-timing recording from the idle physical StickS3. */
    const uint32_t noise[] = {
        78,837,197,787,157,2483,260,473,197,606,197,1922,120,792,199,910,
        171,1822,118,934,198,1866,201,1809,195,792,199,1839,199,2947,197,833,
        282,1764,197,927,193,770,174,1831,176,933,170,572,60,178,78,931,
        197,839,199,820,201,2938,198,817,199,1928,170,2940,123,3047,169,581,
        201,800,174,792,75,941,200,5016,200,819,176,3925,197,1865,224,843,
        165,2964,197,818,199,802,198,4122,68,814,199,10378,199,918,120,666,
        120,3116,75,3007,197,805,199,14618,198,4090,67
    };
    _Static_assert(sizeof(noise)/sizeof(noise[0]) == 107, "Captured frame length");
    assert(!infrared_rx_raw_has_mark(noise, 107, BOARD_IR_RX_RAW_MIN_MARK_US));
    const uint32_t nec[] = {9000,4500,560,560,560,1690,560,50000};
    const uint32_t rc5[] = {889,889,1778,889,889,1778};
    const uint32_t rc6[] = {2666,889,444,444,889,444};
    const uint32_t sirc[] = {2400,600,600,600,1200,600};
    const uint32_t short_mark_long_space[] = {100,9000,120,50000,200};
    assert(infrared_rx_raw_has_mark(nec, 8, BOARD_IR_RX_RAW_MIN_MARK_US));
    assert(infrared_rx_raw_has_mark(rc5, 6, BOARD_IR_RX_RAW_MIN_MARK_US));
    assert(infrared_rx_raw_has_mark(rc6, 6, BOARD_IR_RX_RAW_MIN_MARK_US));
    assert(infrared_rx_raw_has_mark(sirc, 6, BOARD_IR_RX_RAW_MIN_MARK_US));
    assert(!infrared_rx_raw_has_mark(short_mark_long_space, 5, BOARD_IR_RX_RAW_MIN_MARK_US));
    assert(!infrared_rx_raw_has_mark(NULL, 2, BOARD_IR_RX_RAW_MIN_MARK_US));
    assert(!infrared_rx_raw_has_mark(nec, 1, BOARD_IR_RX_RAW_MIN_MARK_US));
    const uint32_t boundary[] = {300, 100, 299};
    assert(infrared_rx_raw_has_mark(boundary, 3, BOARD_IR_RX_RAW_MIN_MARK_US));
    puts("PASS: captured idle interference rejected; common IR timing records and boundary marks preserved");
}
