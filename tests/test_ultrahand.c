/* Checks the files written for Ultrahand, on a fake SD card that holds one file. */
#include <string.h>

#include "check.h"
#include "ultrahand.h"

#define FOLDER "/config/ultrahand/notifications"

static bool g_installed = true;
static bool g_has_folder;
static char g_path[FS_MAX_PATH];  // Empty without a file.
static char g_data[8192];
static size_t g_size;
static int g_open_count;  // Services, file systems and files.
static int g_calls_before_failure = -1;

static Result maybeFail(void) {
    return g_calls_before_failure >= 0 && g_calls_before_failure-- == 0 ? 1 : 0;
}

/* The console reads the whole buffer, so nothing can follow the name. */
static void checkPath(const char* path) {
    for (size_t i = strlen(path); i < FS_MAX_PATH; i++) {
        CHECK(path[i] == '\0');
    }
}

u64 armGetSystemTick(void) {
    return 1234;
}
Result fsInitialize(void) {
    const Result rc = maybeFail();
    g_open_count += R_SUCCEEDED(rc);
    return rc;
}
void fsExit(void) {
    g_open_count--;
}
Result fsOpenSdCardFileSystem(FsFileSystem* out) {
    (void)out;
    return fsInitialize();
}
void fsFsClose(FsFileSystem* fs) {
    (void)fs;
    g_open_count--;
}
Result fsFsGetEntryType(FsFileSystem* fs, const char* path, FsDirEntryType* out) {
    (void)fs;
    (void)out;
    checkPath(path);
    return g_installed && (g_has_folder || strcmp(path, "/config/ultrahand") == 0) ? 0 : 1;
}
Result fsFsCreateDirectory(FsFileSystem* fs, const char* path) {
    (void)fs;
    checkPath(path);
    CHECK(strcmp(path, FOLDER) == 0);
    g_has_folder = true;
    return 0;
}
Result fsFsCreateFile(FsFileSystem* fs, const char* path, s64 size, u32 option) {
    (void)fs;
    (void)option;
    checkPath(path);
    CHECK(g_path[0] == '\0' && size > 0 && (size_t)size <= sizeof(g_data));
    if (R_FAILED(maybeFail())) {
        return 1;
    }
    strcpy(g_path, path);
    g_size = (size_t)size;
    return 0;
}
Result fsFsOpenFile(FsFileSystem* fs, const char* path, u32 mode, FsFile* out) {
    (void)mode;
    (void)out;
    CHECK(strcmp(path, g_path) == 0);
    return fsOpenSdCardFileSystem(fs);
}
Result fsFsDeleteFile(FsFileSystem* fs, const char* path) {
    (void)fs;
    checkPath(path);
    CHECK(strcmp(path, g_path) == 0);
    g_path[0] = '\0';
    return 0;
}
Result fsFsRenameFile(FsFileSystem* fs, const char* path, const char* new_path) {
    (void)fs;
    checkPath(new_path);
    CHECK(strcmp(path, g_path) == 0 && strstr(path, ".tmp") != NULL);
    if (R_FAILED(maybeFail())) {
        return 1;
    }
    strcpy(g_path, new_path);
    return 0;
}
Result fsFsCommit(FsFileSystem* fs) {
    (void)fs;
    return maybeFail();
}
Result fsFileWrite(FsFile* file, s64 offset, const void* data, u64 size, u32 option) {
    (void)file;
    (void)option;
    CHECK(offset == 0 && size == g_size);
    memcpy(g_data, data, size);
    return maybeFail();
}
void fsFileClose(FsFile* file) {
    fsFsClose(file);
}

static NotifyContent g_content;

static NotifyContent* describe(const char* title, const char* text, NotifyType type) {
    memset(&g_content, 0, sizeof(g_content));
    strcpy(g_content.title, title);
    strcpy(g_content.text, text);
    g_content.look.type = (u8)type;
    return &g_content;
}

static void expect(const NotifyContent* content, u32 duration_ms, const char* json) {
    g_path[0] = '\0';
    CHECK(R_SUCCEEDED(ultrahandNotify(content, duration_ms)) && g_open_count == 0);
    CHECK(strcmp(g_path, FOLDER "/sw2notify-1234.notify") == 0);
    CHECK(g_size == strlen(json) && memcmp(g_data, json, g_size) == 0);
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    expect(describe("", "Bonjour", NotifyType_Plain), 3000,
           "{\"text\":\"Bonjour\",\"duration\":3000}");
    CHECK(g_has_folder);
    expect(describe("Envoi", "Reçu", NotifyType_Success), 3000,
           "{\"title\":\"\uE14B Envoi\",\"text\":\"Reçu\",\"duration\":3000}");
    expect(describe("", "Raté", NotifyType_Error), 3000,
           "{\"text\":\"\uE14C Raté\",\"duration\":3000}");
    expect(describe("", "Un \"C:\\\"\nfin", NotifyType_Plain), 3000,
           "{\"text\":\"Un \\\"C:\\\\\\\"\\u000afin\",\"duration\":3000}");

    // The style marks of card.h.
    expect(describe("", "\x01Gras\x01 et \x02italique\x02", NotifyType_Plain), 3000,
           "{\"text\":\"Gras et italique\",\"duration\":3000}");

    // Never 0, which Ultrahand keeps on screen until the user closes it.
    expect(describe("", "Court", NotifyType_Plain), 0, "{\"text\":\"Court\",\"duration\":500}");
    expect(describe("", "Long", NotifyType_Plain), 60000, "{\"text\":\"Long\",\"duration\":30000}");

    // The longest texts, with the characters that take the most room.
    NotifyContent* longest = describe("", "", NotifyType_Warning);
    memset(longest->title, 3, sizeof(longest->title) - 1);
    memset(longest->text, 3, sizeof(longest->text) - 1);
    g_path[0] = '\0';
    CHECK(R_SUCCEEDED(ultrahandNotify(longest, 3000)));
    CHECK(g_size > 6 * 1278 && g_data[g_size - 1] == '}');
    FILE* file = fopen(argv[1], "wb");
    CHECK(file != NULL && fwrite(g_data, g_size, 1, file) == 1 && fclose(file) == 0);

    // Nothing is written for Ultrahand to find, or left open, when a step fails.
    g_path[0] = '\0';
    CHECK(R_FAILED(ultrahandNotify(describe("Titre", "", NotifyType_Plain), 3000)));
    g_installed = false;
    CHECK(R_FAILED(ultrahandNotify(describe("", "Absent", NotifyType_Plain), 3000)));
    CHECK(g_path[0] == '\0' && g_open_count == 0);
    g_installed = true;
    for (int i = 0; i < 6; i++) {
        g_calls_before_failure = i;
        CHECK(R_FAILED(ultrahandNotify(describe("", "Panne", NotifyType_Plain), 3000)));
        CHECK(g_path[0] == '\0' && g_open_count == 0);
    }
    puts("ultrahand ok");
    return 0;
}
