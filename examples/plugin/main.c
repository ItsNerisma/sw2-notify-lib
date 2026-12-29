/* The smallest kaiHEN plugin that shows a notification. It also draws those of the other
 * homebrew that use the library: this is what handleCommand is for. */
#include <kaihen/plugin.h>
#include <switch.h>

#include "notify.h"

/* HEN gives a plugin its services, so libounce must not open those of an application. */
u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x200000;  // 2 MiB.
void __appInit(void) {}
void __appExit(void) {}

static Result handleCommand(u32 command_id, const void* input, size_t input_size, void* output,
                            size_t* output_size, void* context) {
    (void)context;
    if (notifyHandleCommand(command_id, input, input_size, output, output_size)) {
        return 0;
    }
    // Handle your own commands here.
    return MAKERESULT(Module_Libnx, LibnxError_BadInput);
}

/* What your plugin does, until HEN asks it to stop. */
static Result run(Handle exit_event) {
    notifyShow(&(Notification){.title = "My plugin", .text = "Hello!"});
    return svcWaitSynchronizationSingle(exit_event, UINT64_MAX);
}

static Result runWithNotifications(PluginService* service, Handle ready_event) {
    Handle exit_event = INVALID_HANDLE;  // Belongs to the service.
    Result rc = pluginServiceAcceptExit(service, &exit_event);
    if (R_SUCCEEDED(rc)) {
        rc = svcSignalEvent(ready_event);  // HEN waits at most five seconds for it.
    }
    if (R_SUCCEEDED(rc)) {
        notifyInitialize();
        rc = run(exit_event);
        notifyExit();
    }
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
        rc = runWithNotifications(&service, ready_event);
        pluginServiceStop(&service);
    }
    pluginRuntimeExit();
    return (int)rc;
}
