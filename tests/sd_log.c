#include "sd_log.h"

#include <stdio.h>
#include <string.h>
#include <switch.h>

/* The console reads the whole path, so the rest of it must be zero. */
static const char PATH[FS_MAX_PATH] = "/" SD_LOG_NAME ".log";

static void append(FsFileSystem* sd, const char* line) {
    (void)fsFsCreateFile(sd, PATH, 0, 0);  // Fails when the file exists.
    FsFile file;
    if (R_FAILED(fsFsOpenFile(sd, PATH, FsOpenMode_Write | FsOpenMode_Append, &file))) {
        return;
    }
    s64 size = 0;
    if (R_SUCCEEDED(fsFileGetSize(&file, &size))) {
        (void)fsFileWrite(&file, size, line, strlen(line), FsWriteOption_Flush);
    }
    fsFileClose(&file);
}

void sdLog(const char* message) {
    char line[320];
    const u64 now_ms = armTicksToNs(armGetSystemTick()) / 1000000;
    (void)snprintf(line, sizeof(line), "%8llu ms  %s\n", (unsigned long long)now_ms, message);
    if (R_FAILED(fsInitialize())) {
        return;
    }
    FsFileSystem sd;
    if (R_SUCCEEDED(fsOpenSdCardFileSystem(&sd))) {
        append(&sd, line);
        fsFsClose(&sd);
    }
    fsExit();
}
