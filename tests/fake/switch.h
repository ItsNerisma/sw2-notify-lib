#pragma once

/* The few libounce names that the library uses, for tests/test_library.c. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef u32 Result;
typedef u32 Handle;
typedef int Mutex;
typedef struct {
    bool signal;
} UEvent;
typedef struct {
    u64 pid;
} Service;
typedef struct {
    Handle session;
} TipcService;
typedef struct {
    const u8* address;
} PlFontData;
typedef enum {
    PlSharedFontType_Standard,
    PlSharedFontType_ChineseSimplified,
    PlSharedFontType_ExtChineseSimplified,
    PlSharedFontType_ChineseTraditional,
    PlSharedFontType_KO,
    PlSharedFontType_NintendoExt,
} PlSharedFontType;

#define INVALID_HANDLE 0u
#define CUR_PROCESS_HANDLE 1u
#define PlServiceType_User 0
#define MAKERESULT(module, description) ((Result)((module) | (description) << 9))
#define Module_Libnx 345
#define LibnxError_OutOfMemory 2
#define LibnxError_NotFound 3
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)

static inline void mutexLock(Mutex* mutex) {
    if (*mutex) {
        __builtin_trap();  // One thread: locking twice would be a deadlock.
    }
    *mutex = 1;
}
static inline void mutexUnlock(Mutex* mutex) {
    *mutex = 0;
}

/* As in libounce, for touch.h. */
typedef struct {
    u32 finger_id;
    u32 x;
    u32 y;
} HidTouchState;
typedef struct {
    u64 sampling_number;
    s32 count;
    HidTouchState touches[16];
} HidTouchScreenState;

u64 armGetSystemTick(void);
#define armTicksToNs(tick) (tick)
Result svcGetProcessId(u64* out_pid, Handle process);
static inline void ueventSignal(UEvent* event) {
    event->signal = true;
}
bool envIsNso(void);
void serviceClose(Service* service);
Result fakeDispatch(Service* service, u32 command, const void* in, size_t in_size, void* out);
#define serviceDispatchInOut(service, command, in, out) \
    fakeDispatch(service, command, &(in), sizeof(in), &(out))
Result plInitialize(int type);
void plExit(void);
Result plGetSharedFontByType(PlFontData* out_font, PlSharedFontType type);

/* From libounce's switch/nro.h, for tests/test_nro_icon.c. */
#define NROHEADER_MAGIC 0x304f524e
#define NROASSETHEADER_MAGIC 0x54455341
#define NROASSETHEADER_VERSION 0
typedef struct {
    u32 unused;
    u32 mod_offset;
    u8 padding[8];
} NroStart;
typedef struct {
    u32 file_off;
    u32 size;
} NroSegment;
typedef struct {
    u32 magic;
    u32 unk1;
    u32 size;
    u32 unk2;
    NroSegment segments[3];
    u32 bss_size;
    u32 unk3;
    u8 build_id[0x20];
    u8 padding[0x20];
} NroHeader;
typedef struct {
    u64 offset;
    u64 size;
} NroAssetSection;
typedef struct {
    u32 magic;
    u32 version;
    NroAssetSection icon;
    NroAssetSection nacp;
    NroAssetSection romfs;
} NroAssetHeader;

/* For tests/test_ultrahand.c. */
typedef int64_t s64;
typedef struct {
    int unused;
} FsFileSystem;
typedef FsFileSystem FsFile;
typedef int FsDirEntryType;
#define FS_MAX_PATH 0x301
#define FsOpenMode_Write 2
#define FsWriteOption_Flush 1
#define LibnxError_BadInput 11
Result fsInitialize(void);
void fsExit(void);
Result fsOpenSdCardFileSystem(FsFileSystem* out);
void fsFsClose(FsFileSystem* fs);
Result fsFsGetEntryType(FsFileSystem* fs, const char* path, FsDirEntryType* out);
Result fsFsCreateDirectory(FsFileSystem* fs, const char* path);
Result fsFsCreateFile(FsFileSystem* fs, const char* path, s64 size, u32 option);
Result fsFsOpenFile(FsFileSystem* fs, const char* path, u32 mode, FsFile* out);
Result fsFsDeleteFile(FsFileSystem* fs, const char* path);
Result fsFsRenameFile(FsFileSystem* fs, const char* path, const char* new_path);
Result fsFsCommit(FsFileSystem* fs);
Result fsFileWrite(FsFile* file, s64 offset, const void* data, u64 size, u32 option);
void fsFileClose(FsFile* file);
