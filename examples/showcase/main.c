/* A graphical homebrew to try every option. This file only connects it to the console:
 * see notifications.c for the calls to the library, and ui.c for the screen. */
#include <stdio.h>
#include <switch.h>

#include "notify.h"
#include "notifications.h"
#include "ui.h"
#ifdef SD_LOG_NAME
#include "../../tests/sd_log.h"
#endif

#define FRAME_NS 16666667ll

/* The space of the positions that HID reports. */
#define TOUCH_WIDTH 1280u
#define TOUCH_HEIGHT 720u

typedef struct {
    Ui ui;
    PadState pad;
    bool touched;           // In the last frame.
    NotifyState last_state;  // As drawn.
} Demo;

/* Returns false to quit. */
static bool act(const Ui* ui, UiAction action) {
    switch (action) {
    case UiAction_Send:
        notificationsSend(ui);
        break;
    case UiAction_Everywhere:
        notificationsSendEverywhere(ui);
        break;
    case UiAction_Upload:
        notificationsStartUpload(ui);
        break;
    case UiAction_Close:
        notificationsCloseLast();
        break;
    case UiAction_Quit:
        return false;
    case UiAction_None:
        break;
    }
    return true;
}

static UiAction readPad(Demo* demo, bool* out_changed) {
    static const struct {
        u64 button;
        UiAction action;
    } actions[] = {
        {HidNpadButton_A, UiAction_Send},   {HidNpadButton_B, UiAction_Everywhere},
        {HidNpadButton_X, UiAction_Upload}, {HidNpadButton_Y, UiAction_Close},
        {HidNpadButton_Plus, UiAction_Quit},
    };
    padUpdate(&demo->pad);
    const u64 pressed = padGetButtonsDown(&demo->pad);
    *out_changed = pressed != 0;
    if (pressed & HidNpadButton_AnyUp) {
        uiMove(&demo->ui, -1);
    }
    if (pressed & HidNpadButton_AnyDown) {
        uiMove(&demo->ui, 1);
    }
    if (pressed & HidNpadButton_AnyLeft) {
        uiChange(&demo->ui, -1);
    }
    if (pressed & HidNpadButton_AnyRight) {
        uiChange(&demo->ui, 1);
    }
    for (u32 i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) {
        if (pressed & actions[i].button) {
            return actions[i].action;
        }
    }
    return UiAction_None;
}

static UiAction readTouch(Demo* demo, bool* out_changed) {
    HidTouchScreenState state = {0};
    const bool touched = hidGetTouchScreenStates(&state, 1) != 0 && state.count > 0;
    const bool started = touched && !demo->touched;
    demo->touched = touched;
    if (!started) {
        return UiAction_None;
    }
    *out_changed = true;
    const HidTouchState* touch = &state.touches[0];
    return uiTouch(&demo->ui, touch->x * UI_WIDTH_PX / TOUCH_WIDTH,
                   touch->y * UI_HEIGHT_PX / TOUCH_HEIGHT);
}

static bool draw(Demo* demo, Framebuffer* framebuffer) {
    Ui* ui = &demo->ui;
    static const char* const states[] = {"ended", "waiting", "visible"};
    const NotificationCounts* counts = notificationsGetCounts();
    (void)snprintf(ui->status, sizeof(ui->status),
                   "Sent %u    Refused %u (six at a time)    Last one %s    Last touch %u, %u",
                   counts->sent_count, counts->refused_count, states[demo->last_state],
                   (unsigned)ui->touch_x_px, (unsigned)ui->touch_y_px);
    u32 stride_bytes = 0;
    u32* pixels = framebufferBegin(framebuffer, &stride_bytes);
    if (pixels == NULL) {
        return false;
    }
    uiDraw(ui, pixels, stride_bytes / sizeof(*pixels));
    framebufferEnd(framebuffer);
    return true;
}

static void run(Demo* demo, Framebuffer* framebuffer) {
    // Only draw what changed: the last image stays on the screen.
    bool changed = true;
    while (appletMainLoop()) {
        if (changed && !draw(demo, framebuffer)) {
            return;
        }
        svcSleepThread(FRAME_NS);
        UiAction action = readPad(demo, &changed);
        const UiAction touched = readTouch(demo, &changed);
        if (action == UiAction_None) {
            action = touched;
        }
        if (action != UiAction_None && !act(&demo->ui, action)) {
            return;
        }
        notificationsContinueUpload();
        const NotifyState state = notificationsGetLastState();
        changed |= state != demo->last_state;
        demo->last_state = state;
    }
}

static Result openFont(void) {
    Result rc = plInitialize(PlServiceType_User);
    if (R_FAILED(rc)) {
        return rc;
    }
    PlFontData font;
    rc = plGetSharedFontByType(&font, PlSharedFontType_Standard);
    if (R_SUCCEEDED(rc) && !uiAddFont(font.address)) {
        rc = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }
    if (R_FAILED(rc)) {
        plExit();
    }
    return rc;
}

int main(void) {
    static Demo demo;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&demo.pad);
    hidInitializeTouchScreen();

    Result rc = openFont();
    if (R_FAILED(rc)) {
        return 1;
    }
    Framebuffer framebuffer;
    rc = framebufferCreate(&framebuffer, nwindowGetDefault(), UI_WIDTH_PX, UI_HEIGHT_PX,
                           PIXEL_FORMAT_RGBA_8888, 2);
    if (R_SUCCEEDED(rc)) {
        rc = framebufferMakeLinear(&framebuffer);
        if (R_SUCCEEDED(rc)) {
#ifdef SD_LOG_NAME
            notifySetLogger(sdLog, true);
#endif
            notifyInitialize();
            run(&demo, &framebuffer);
            notifyExit();
        }
        framebufferClose(&framebuffer);
    }
    plExit();
    return R_SUCCEEDED(rc) ? 0 : 1;
}
