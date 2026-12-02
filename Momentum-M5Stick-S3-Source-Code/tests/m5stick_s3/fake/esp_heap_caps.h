#pragma once
#include <stddef.h>
#define MALLOC_CAP_SPIRAM 0x400
#define MALLOC_CAP_8BIT 4
void* heap_caps_calloc(size_t count, size_t size, unsigned caps);
