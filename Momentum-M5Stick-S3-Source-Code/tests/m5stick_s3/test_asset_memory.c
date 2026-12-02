#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <asset_file.h>
#include <esp_heap_caps.h>
static unsigned calls;
static bool fail;
void* heap_caps_calloc(size_t count, size_t size, unsigned caps) {
    ++calls;
    assert(count == 1);
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return fail ? NULL : calloc(count, size);
}
int main(void) {
    assert(asset_file_alloc(0) == NULL && calls == 0);
    const size_t sizes[] = {1, 29, 817, 1025, 65536};
    for(unsigned i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i) {
        uint8_t* p = asset_file_alloc(sizes[i]);
        assert(p);
        for(size_t j = 0; j < sizes[i]; ++j) assert(p[j] == 0);
        free(p);
    }
    fail = true;
    unsigned before = calls;
    assert(asset_file_alloc(817) == NULL && calls == before + 1);
    puts("PASS: small/large GUI allocations use zeroed PSRAM; no DRAM fallback on failure");
    return 0;
}
