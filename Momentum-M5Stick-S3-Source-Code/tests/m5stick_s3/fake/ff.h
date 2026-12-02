#pragma once
#include <stdint.h>
#include <stddef.h>
typedef char TCHAR;
typedef unsigned UINT;
typedef uint8_t BYTE;
typedef uint32_t DWORD;
typedef int FRESULT;
#define FR_OK 0
#define FF_MAX_SS 4096
typedef struct { int fs_type; } FATFS;
typedef struct { int unused; } FIL;
typedef struct { int unused; } FF_DIR;
typedef struct { int fmt, n_fat, align, n_root; UINT au_size; } MKFS_PARM;
FRESULT f_read(FIL*, void*, UINT, UINT*);
FRESULT f_write(FIL*, const void*, UINT, UINT*);
FRESULT f_mkfs(const TCHAR*, const MKFS_PARM*, void*, UINT);
FRESULT f_mount(FATFS*, const TCHAR*, int);
