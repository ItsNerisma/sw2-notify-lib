/* A kaiHEN plugin for tests on the console: it sends four notifications when it starts.
 * The Makefile builds it under two names, to see two homebrew share a stack. */
#include <kaihen/plugin.h>
#include <stdio.h>
#include <switch.h>

#include "notify.h"
#include "sd_log.h"

#define NOTIFICATION_COUNT 4u
#define SEND_INTERVAL_NS 1000000000ull
#define DURATION_MS 4000u
#define ICON_SIZE_PX 64

/* A plugin has no services until HEN hands them over, so libounce's default
 * application setup must not run. */
u32 __nx_applet_type = AppletType_None;
/* The smallest heap: the library borrows more while a notification is on screen. */
size_t __nx_heap_size = 0x200000;

void __appInit(void) {}
void __appExit(void) {}

static Result handleCommand(u32 command_id, const void* input, size_t input_size, void* output,
                            size_t* output_size, void* context) {
    (void)context;
    if (notifyHandleCommand(command_id, input, input_size, output, output_size)) {
        return 0;
    }
    return MAKERESULT(Module_Libnx, LibnxError_BadInput);
}

/* Draws a disc on a transparent background, in a color that tells the two demos
 * apart. */
static void fillIcon(u8* rgba) {
    for (int y = 0; y < ICON_SIZE_PX; y++) {
        for (int x = 0; x < ICON_SIZE_PX; x++) {
            // Distances from the center, in half pixels.
            const int dx = 2 * x + 1 - ICON_SIZE_PX;
            const int dy = 2 * y + 1 - ICON_SIZE_PX;
            u8* pixel = rgba + (y * ICON_SIZE_PX + x) * 4;
            pixel[0] = (u8)(DEMO_COLOR >> 16);
            pixel[1] = (u8)(DEMO_COLOR >> 8);
            pixel[2] = (u8)DEMO_COLOR;
            pixel[3] = dx * dx + dy * dy < ICON_SIZE_PX * ICON_SIZE_PX ? 0xFF : 0;
        }
    }
}

/* Sends faster than the notifications disappear, so that they pile up. */
static void sendNotifications(Handle exit_event) {
    static u8 icon[ICON_SIZE_PX * ICON_SIZE_PX * 4];
    fillIcon(icon);
    for (u32 i = 1; i <= NOTIFICATION_COUNT; i++) {
        char text[64];
        // The third one is taller, to see the others move by different distances.
        (void)snprintf(text, sizeof(text), "Notification %u sur %u%s", (unsigned)i,
                       NOTIFICATION_COUNT, i == 3 ? "\nsur deux lignes" : "");
        const Notification notification = {
            .title = DEMO_TITLE,
            .text = text,
            .icon_rgba = icon,
            .icon_size_px = ICON_SIZE_PX,
            .duration_ms = DURATION_MS,
        };
        if (notifyShow(&notification) == 0) {
            sdLog("test: refused");
        }
        if (R_SUCCEEDED(svcWaitSynchronizationSingle(exit_event, SEND_INTERVAL_NS))) {
            return;
        }
    }
}

static Result runUntilExitRequest(PluginService* service, Handle ready_event) {
    // The service owns this event and closes it in pluginServiceStop.
    Handle exit_event = INVALID_HANDLE;
    Result rc = pluginServiceAcceptExit(service, &exit_event);
    if (R_FAILED(rc)) {
        return rc;
    }

    // HEN waits five seconds for this event, so the SD card comes after it.
    rc = svcSignalEvent(ready_event);
    if (R_FAILED(rc)) {
        return rc;
    }

    sdLog("test: started");
    notifySetLogger(sdLog, true);
    if (notifyInitialize()) {
        sendNotifications(exit_event);
    }
    rc = svcWaitSynchronizationSingle(exit_event, UINT64_MAX);
    notifyExit();
    sdLog("test: stopped");
    return rc;
}

int main(void) {
    static PluginService service;
    Handle ready_event = INVALID_HANDLE;
    Handle control_session = INVALID_HANDLE;

    Result rc = pluginRuntimeInitializeWithService(&ready_event, &control_session);
    if (R_FAILED(rc)) {
        return (int)rc;
    }

    rc = pluginServiceStart(&service, control_session, handleCommand, NULL);
    if (R_SUCCEEDED(rc)) {
        rc = runUntilExitRequest(&service, ready_event);
        const Result stop_rc = pluginServiceStop(&service);
        if (R_SUCCEEDED(rc)) {
            rc = stop_rc;
        }
    }

    pluginRuntimeExit();
    return (int)rc;
}
