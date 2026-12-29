/* A homebrew for the menu, with one short function for each kind of notification. */
#include <stdio.h>
#include <switch.h>

#include "notify.h"

/* Only the text is required. */
static void showSimple(void) {
    notifyShow(&(Notification){.text = "The file is ready."});
}

/* A type gives a color and a symbol. */
static void showError(void) {
    notifyShow(&(Notification){
        .title = "Backup",
        .text = "The SD card is full.",
        .type = NotifyType_Error,
        .position = NotifyPosition_BottomLeft,
        .duration_ms = 5000,
    });
}

static void showColors(void) {
    notifyShow(&(Notification){
        .title = "Theme",
        .text = "A background and a text color are enough.",
        .colors = {.background = NOTIFY_RGB(245, 245, 250), .text = NOTIFY_RGB(30, 30, 40)},
    });
}

/* Stands for your own work. Returns false once everything has arrived. */
static bool receiveSome(uint64_t* received, uint64_t size) {
    svcSleepThread(50000000);  // 50 ms.
    *received += size / 60;
    return *received < size;
}

/* One card, which changes until the file has arrived. */
static void showProgress(void) {
    const uint64_t size = 60000000;
    Notification notification = {.title = "Download", .text = "photos.zip", .progress_total = size};
    const NotifyId id = notifyShow(&notification);
    while (receiveSome(&notification.progress, size)) {
        notifyUpdate(id, &notification);
    }

    const Notification done = {
        .title = "Download", .text = "File received", .type = NotifyType_Success};
    if (!notifyUpdate(id, &done)) {
        notifyShow(&done);  // The user closed the first card.
    }
}

int main(void) {
    // Early, because the library then prepares itself in the background.
    notifyInitialize();
    notifyUseNroIcon();

    consoleInit(NULL);
    printf("A: simple\nB: error\nX: progress\nY: colors\n+: quit\n");
    consoleUpdate(NULL);

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 pressed = padGetButtonsDown(&pad);
        if (pressed & HidNpadButton_Plus) {
            break;
        }
        if (pressed & HidNpadButton_A) {
            showSimple();
        }
        if (pressed & HidNpadButton_B) {
            showError();
        }
        if (pressed & HidNpadButton_X) {
            showProgress();
        }
        if (pressed & HidNpadButton_Y) {
            showColors();
        }
        consoleUpdate(NULL);
    }

    consoleExit(NULL);
    notifyExit();
    return 0;
}
