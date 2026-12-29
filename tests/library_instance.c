/* One homebrew of test_library.c: the library without its thread, whose steps the
 * test calls itself. Each copy of this shared object has its own variables. */
#include "leader.h"
#include "outbox.h"
#include "screen.h"
#include "touch.h"
#include "trace.h"

bool g_trace_enabled = true;  // logLine is in test_library.c.

void instanceStart(void) {
    static UEvent wake_event;  // The test calls the steps itself.
    leaderStart(SCREEN_STACK_HEIGHT_PX, SCREEN_GAP_PX, &wake_event);
    outboxPrepare();
}

void instanceStep(void) {
    (void)screenCheckTouch();
    outboxUpdate();
    screenUpdate();
    if (screenIsBusy()) {
        outboxDisplayBusy();
    }
    leaderUpdate();
}

void instanceExit(void) {
    outboxClear();
    screenClose();
    leaderStop();
}

NotifyId instanceSend(const Notification* notification) {
    return outboxShow(notification);
}

bool instanceChange(NotifyId id, const Notification* notification) {
    return outboxChange(id, notification);
}

NotifyState instanceGetState(NotifyId id) {
    return outboxGetState(id);
}

void instanceClose(NotifyId id) {
    outboxClose(id);
}

bool instanceSetDefaults(const Notification* defaults) {
    return outboxSetDefaults(defaults);
}

bool instanceServe(const void* request, void* reply) {
    return leaderHandle(request, reply);
}

bool instanceIsIdle(void) {
    return outboxIsEmpty() && !leaderIsActive();
}
