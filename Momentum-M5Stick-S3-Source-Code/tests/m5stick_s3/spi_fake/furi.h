#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <assert.h>
#define UNUSED(x) ((void)(x))
#define furi_check(x, ...) assert(x)
#define FuriWaitForever UINT32_MAX
#define portMAX_DELAY UINT32_MAX
typedef int FuriMutex;
enum {FuriMutexTypeRecursive, FuriStatusOk};
FuriMutex* furi_mutex_alloc(int type);
int furi_mutex_acquire(FuriMutex* mutex, uint32_t timeout);
int furi_mutex_release(FuriMutex* mutex);
