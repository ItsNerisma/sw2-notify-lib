/* libounce's windows need a graphics session from AM, which a plugin does not
 * have. This module uses vi2:v to own a display client and vi2:m2 to route that
 * client to the screen. libounce does not wrap these commands. Their numbers and
 * layouts were checked against libultrahand (bad1966) and libounce's vi2.c. */
#include "overlay.h"

#include <string.h>

#include "clock.h"
#include "hen.h"
#include "loan.h"
#include "trace.h"

#define DISPLAY_ADMIN_SELECTOR 7u
#define ROUTING_SELECTOR 0x8001u

/* "TOST" in the upper half, so that these IDs differ from Ultrahand's. */
#define PROCESS_KEY 0x544F535400000001ull
#define LAYER_TOKEN 0x544F535400000002ull
#define FIRST_CLIENT_ID 0x544F5354ull
#define CLIENT_ID_COUNT 16u
#define RESULT_CLIENT_ID_TAKEN MAKERESULT(114, 9)

#define ROUTE_KIND_CLIENT 1ull
#define ROUTING_DISABLED 1u
#define ROUTING_ENABLED 2u

#define FIRST_IMAGE_ID 1u
#define IMAGE_COUNT_PLUGIN 2u
/* The console releases an image later when an NRO is on the screen: with two, frames were
 * 24 ms apart instead of 15. */
#define IMAGE_COUNT_NRO 3u
#define DISPLAY_NOTIFICATION 1u
#define LAYER_DESTROY_NOTIFICATION 2u
#define LAYER_AVAILABLE_NOTIFICATION 3u
#define NOTIFICATION_LIMIT_MAX 0x3ffu

#define HOME_MENU_PROGRAM_ID 0x0400000000001000ull
/* libultrahand prefers this process to the HOME menu when it exists. */
#define HOME_DRAWING_PROGRAM_ID 0x0400000000000072ull

#define PAGE_SIZE_BYTES 0x1000u
_Static_assert(IMAGE_SIZE_BYTES % PAGE_SIZE_BYTES == 0, "whole pages");

#define BLOCK_ROW_BYTES (IMAGE_PITCH_BYTES * IMAGE_BLOCK_HEIGHT_PX)

#define REFRESH_NS 17000000ll
#define RELEASE_ATTEMPTS 12u

/* VI2 sometimes refuses the second image of a layer that was just shown. */
#define RESULT_PRESENT_REFUSED MAKERESULT(114, 1)
#define PRESENT_ATTEMPTS 12u

#define SCREEN_POLL_NS 1000000ll
#define SCREEN_POLL_LIMIT 50u

static u64 packName(const char* name) {
    u64 packed = 0;
    memcpy(&packed, name, strnlen(name, sizeof(packed)));
    return packed;
}

/* An NRO opens services through manager, which this function opens for the first one. */
static Result openRootService(Handle* manager, const char* name, TipcService* out) {
    Handle handle = INVALID_HANDLE;
    Result rc = 0;
    if (envIsNso()) {
        rc = smGetServiceOriginal(&handle, smEncodeName(name));
    } else {
        if (*manager == INVALID_HANDLE) {
            rc = henOpenServiceManager(manager);
        }
        if (R_SUCCEEDED(rc)) {
            rc = henOpenSystemService(*manager, name, &handle);
        }
    }
    if (R_SUCCEEDED(rc)) {
        tipcCreate(out, handle);
    }
    return rc;
}

static Result openChildService(TipcService* root, u32 selector, TipcService* out) {
    return tipcDispatchIn(root, 1, selector, .out_num_objects = 1, .out_objects = out);
}

static void closeService(TipcService* service) {
    if (service->session != INVALID_HANDLE) {
        tipcClose(service);
    }
}

static Result logFailure(const char* step, Result rc) {
    // The caller handles a busy display, which it can meet many times in a row.
    if (R_FAILED(rc) && rc != OVERLAY_RESULT_BUSY) {
        logLine("overlay: %s failed rc=0x%08x", step, (unsigned)rc);
    }
    return rc;
}

/* vi2:v display administration */

static Result bindProcess(TipcService* admin) {
    const struct {
        u64 key;
        u32 mode;
    } NX_PACKED in = {PROCESS_KEY, 0};
    _Static_assert(sizeof(in) == 12, "bind process input size");
    return tipcDispatchIn(admin, 321, in, .in_num_handles = 1,
                          .in_handles = {CUR_PROCESS_HANDLE});
}

static Result unbindProcess(TipcService* admin) {
    const u64 key = PROCESS_KEY;
    return tipcDispatchIn(admin, 322, key);
}

static Result createClient(TipcService* admin, u64 client_id, TipcService* out_client,
                           u32* out_slot) {
    const struct {
        u64 client_id;
        u64 flags;
    } in = {client_id, 0};
    return tipcDispatchInOut(admin, 101, in, *out_slot, .out_num_objects = 1,
                             .out_objects = out_client);
}

static Result destroyClient(TipcService* admin, u32 slot) {
    return tipcDispatchIn(admin, 102, slot);
}

static Result mapMemory(TipcService* admin, const void* address, u64 size, u32* out_handle) {
    const struct {
        u64 key;
        u64 address;
        u64 size;
    } in = {PROCESS_KEY, (uintptr_t)address, size};
    return tipcDispatchInOut(admin, 323, in, *out_handle);
}

static Result unmapMemory(TipcService* admin, u32 memory_handle) {
    const struct {
        u64 key;
        u32 memory_handle;
    } NX_PACKED in = {PROCESS_KEY, memory_handle};
    _Static_assert(sizeof(in) == 12, "unmap memory input size");
    return tipcDispatchIn(admin, 324, in);
}

/* Registers the copies, which lie one after the other in memory. */
static Result registerImages(TipcService* admin, u32 client_slot, u32 memory_handle,
                             u32 image_count) {
    typedef struct {
        u32 format;
        u16 last_x;
        u16 last_y;
        u32 plane_offset;
        u32 image_size;
        u64 reserved;
        u64 plane_layout;
        u32 pitch_gobs;
        u32 block_height_log2_gobs;
        u8 unused[0x58];
    } ImageDescription;
    _Static_assert(sizeof(ImageDescription) == 0x80, "image description size");

    const struct {
        u32 client_slot;
        u32 first_image_id;
        ImageDescription description;
        u32 flags;
        u32 image_count;
        u64 first_address;
        u64 last_address;
        u32 memory_handle;
        u64 reserved;
    } NX_PACKED in = {
        .client_slot = client_slot,
        .first_image_id = FIRST_IMAGE_ID,
        .description = {
            .format = 0x8402,  // RGBA8, premultiplied alpha (2 << 14).
            .last_x = IMAGE_WIDTH_PX - 1,
            .last_y = IMAGE_HEIGHT_PX - 1,
            .image_size = IMAGE_SIZE_BYTES,
            // Block-linear, RGBA component order. According to libultrahand, VI2 then
            // rotates the image for the handheld panel, as it does for games.
            .plane_layout = 0xE4030608,
            .pitch_gobs = IMAGE_PITCH_BYTES / IMAGE_GOB_WIDTH_BYTES,
            .block_height_log2_gobs = 1,
        },
        .image_count = image_count,
        .first_address = (u64)memory_handle << 32,
        .last_address = ((u64)memory_handle << 32) | (image_count * IMAGE_SIZE_BYTES - 1),
        .memory_handle = memory_handle,
    };
    _Static_assert(sizeof(in) == 172, "register images input size");
    return tipcDispatchIn(admin, 241, in);
}

/* vi2:m2 routing */

static Result routeScreen(TipcService* routing, const char* screen, u64 client_id) {
    const struct {
        u64 screen;
        u64 kind;
        u64 client_id;
    } in = {packName(screen), ROUTE_KIND_CLIENT, client_id};
    return tipcDispatchIn(routing, 521, in);
}

static Result setRouting(TipcService* routing, u32 mode) {
    return tipcDispatchIn(routing, 526, mode);
}

/* Display client: the same commands as libounce's vi2.c, on our own session */

static Result openNotifications(TipcService* client, Handle* out_event) {
    u32 limit = 0;
    const Result rc = tipcDispatchOut(client, 1, limit);
    if (R_FAILED(rc)) {
        return rc;
    }
    if (limit > NOTIFICATION_LIMIT_MAX) {
        limit = NOTIFICATION_LIMIT_MAX;
    }
    return tipcDispatchIn(client, 11, limit,
                          .out_handle_attrs = {SfOutHandleAttr_HipcCopy},
                          .out_handles = out_event);
}

static Result openDisplay(TipcService* client, u64 display) {
    const struct {
        u64 display;
        u32 notification;
    } NX_PACKED in = {display, DISPLAY_NOTIFICATION};
    _Static_assert(sizeof(in) == 12, "open display input size");
    return tipcDispatchIn(client, 101, in);
}

static Result createLayer(TipcService* client) {
    const struct {
        u64 token;
        u32 destroy_notification;
        u32 available_notification;
    } in = {LAYER_TOKEN, LAYER_DESTROY_NOTIFICATION, LAYER_AVAILABLE_NOTIFICATION};
    return tipcDispatchIn(client, 201, in);
}

static Result attachLayer(TipcService* client, u64 display) {
    const struct {
        u64 token;
        u64 display;
    } in = {LAYER_TOKEN, display};
    return tipcDispatchIn(client, 251, in);
}

static Result selectLayer(TipcService* client, u64 display, u64 endpoint) {
    const struct {
        u64 display;
        u64 endpoint;
        u64 token;
    } in = {display, endpoint, LAYER_TOKEN};
    return tipcDispatchIn(client, 111, in);
}

static Result clearLayerSelection(TipcService* client, u64 display, u64 endpoint) {
    const struct {
        u64 display;
        u64 endpoint;
    } in = {display, endpoint};
    return tipcDispatchIn(client, 112, in);
}

static Result detachLayer(TipcService* client) {
    const u64 token = LAYER_TOKEN;
    return tipcDispatchIn(client, 252, token);
}

static Result destroyLayer(TipcService* client) {
    const u64 token = LAYER_TOKEN;
    return tipcDispatchIn(client, 202, token);
}

static Result closeDisplay(TipcService* client, u64 display) {
    return tipcDispatchIn(client, 102, display);
}

/* Returns one bit per slot that the display does not hold. */
static Result getFreeSlots(TipcService* client, u64* out_slots) {
    const u64 token = LAYER_TOKEN;
    return tipcDispatchInOut(client, 212, token, *out_slots);
}

static Result presentImage(TipcService* client, u8 index) {
    struct {
        u64 token;
        u8 slot;
        u8 padding[3];
        u32 image_id;
        Vi2PresentOptions options;
        Vi2Dependency producer;
    } in = {.token = LAYER_TOKEN, .slot = index, .image_id = FIRST_IMAGE_ID + index};
    _Static_assert(sizeof(in) == 0x60, "present input size");
    vi2MakeBasicPresentOptions(&in.options, IMAGE_WIDTH_PX, IMAGE_HEIGHT_PX,
                               armGetSystemTick());

    struct {
        u64 available_slots;
        Vi2Dependency release;
    } out;
    _Static_assert(sizeof(out) == 0x18, "present output size");
    return tipcDispatchInOut(client, 229, in, out);
}

/* Setup */

/* VI2 can keep the client of a plugin that crashed until the console restarts,
 * so a taken ID is not an error until all of them are. */
static Result createFreeClient(Overlay* overlay) {
    Result rc = RESULT_CLIENT_ID_TAKEN;
    for (u32 i = 0; i < CLIENT_ID_COUNT && rc == RESULT_CLIENT_ID_TAKEN; i++) {
        overlay->client_id = FIRST_CLIENT_ID + i;
        rc = createClient(&overlay->display_admin, overlay->client_id, &overlay->client,
                          &overlay->client_slot);
    }
    return rc;
}

static Result openClient(Overlay* overlay, Handle* manager) {
    Result rc = logFailure("open vi2:v", openRootService(manager, "vi2:v",
                                                       &overlay->display_root));
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("open display admin",
                        openChildService(&overlay->display_root, DISPLAY_ADMIN_SELECTOR,
                                         &overlay->display_admin));
    }
    if (R_SUCCEEDED(rc)) {
        // A crashed run can leave its binding behind. Failing here is normal.
        (void)unbindProcess(&overlay->display_admin);
        rc = logFailure("bind process", bindProcess(&overlay->display_admin));
        overlay->process_bound = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("create client", createFreeClient(overlay));
    }
    return rc;
}

static Result openImages(Overlay* overlay, size_t extra_size) {
    // The display can only map heap memory, not static buffers.
    overlay->image_count = envIsNso() ? IMAGE_COUNT_PLUGIN : IMAGE_COUNT_NRO;
    const u32 images_size = overlay->image_count * IMAGE_SIZE_BYTES;
    overlay->images = loanOpen(images_size + extra_size);
    if (overlay->images == NULL) {
        return logFailure("allocate images", MAKERESULT(Module_Libnx, LibnxError_OutOfMemory));
    }
    overlay->pixels = overlay->images;
    overlay->extra = overlay->images + images_size;
    memset(overlay->images, 0, images_size);
    armDCacheFlush(overlay->images, images_size);

    Result rc = logFailure("map images", mapMemory(&overlay->display_admin, overlay->images,
                                                   images_size, &overlay->memory_handle));
    if (R_FAILED(rc)) {
        return rc;
    }
    overlay->memory_mapped = true;
    return logFailure("register images", registerImages(&overlay->display_admin,
                                                        overlay->client_slot,
                                                        overlay->memory_handle,
                                                        overlay->image_count));
}

static Result openLayer(Overlay* overlay) {
    TipcService* client = &overlay->client;
    const u64 display = packName("overlay");

    Result rc = logFailure("open notifications",
                           openNotifications(client, &overlay->notification_event));
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("open display", openDisplay(client, display));
        overlay->display_open = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("create layer", createLayer(client));
        overlay->layer_created = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("attach layer", attachLayer(client, display));
        overlay->layer_attached = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("select layer", selectLayer(client, display, packName("default")));
        overlay->layer_selected = R_SUCCEEDED(rc);
    }
    return rc;
}

static Result openRouting(Overlay* overlay, Handle* manager) {
    Result rc = logFailure("open vi2:m2", openRootService(manager, "vi2:m2",
                                                        &overlay->routing_root));
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("open routing", openChildService(&overlay->routing_root,
                                                         ROUTING_SELECTOR, &overlay->routing));
    }
    return rc;
}

Result overlayOpen(Overlay* overlay, size_t extra_size) {
    const u64 start_ms = clockNowMs();
    Handle manager = INVALID_HANDLE;
    Result rc = openClient(overlay, &manager);
    if (R_SUCCEEDED(rc)) {
        rc = openImages(overlay, extra_size);
    }
    if (R_SUCCEEDED(rc)) {
        rc = openLayer(overlay);
    }
    if (R_SUCCEEDED(rc)) {
        rc = openRouting(overlay, &manager);
    }
    if (manager != INVALID_HANDLE) {
        svcCloseHandle(manager);
    }
    TRACE("overlay: opened in %llu ms, rc=0x%08x", (unsigned long long)clockMsSince(start_ms),
          (unsigned)rc);
    if (R_FAILED(rc)) {
        (void)overlayClose(overlay);
    }
    return rc;
}

/* Showing and hiding */

/* Enabling our routing replaces the system's, so screen0 must name the process
 * to keep visible behind the overlay. */
static Result findBackgroundProcess(u64* out_pid) {
    if (!envIsNso()) {
        // An NRO is itself the running application.
        return svcGetProcessId(out_pid, CUR_PROCESS_HANDLE);
    }
    Result rc = pmdmntInitialize();
    if (R_FAILED(rc)) {
        return rc;
    }
    u64 pid = 0;
    rc = pmdmntGetApplicationProcessId(&pid);
    if (R_FAILED(rc) || pid == 0) {
        rc = pmdmntGetProcessId(&pid, HOME_DRAWING_PROGRAM_ID);
    }
    if (R_FAILED(rc) || pid == 0) {
        rc = pmdmntGetProcessId(&pid, HOME_MENU_PROGRAM_ID);
    }
    pmdmntExit();
    if (R_SUCCEEDED(rc) && pid == 0) {
        rc = MAKERESULT(Module_Libnx, LibnxError_NotFound);
    }
    *out_pid = pid;
    return rc;
}

static void waitForFreeImage(Overlay* overlay) {
    for (u32 i = 0; i < SCREEN_POLL_LIMIT; i++) {
        u64 free_slots = 0;
        if (R_FAILED(logFailure("get free slots", getFreeSlots(&overlay->client, &free_slots)))) {
            svcSleepThread(REFRESH_NS);
            return;
        }
        if (free_slots >> overlay->next_image & 1) {
            return;
        }
        svcSleepThread(SCREEN_POLL_NS);
    }
}

void overlayDrawOn(Overlay* overlay, u32 left_px, u32 right_px) {
    // Whole blocks, whose pixels follow each other in memory.
    left_px -= left_px % IMAGE_BLOCK_WIDTH_PX;
    right_px += (IMAGE_BLOCK_WIDTH_PX - right_px % IMAGE_BLOCK_WIDTH_PX) % IMAGE_BLOCK_WIDTH_PX;
    if (overlay->drawn_right_px == 0 || left_px < overlay->drawn_left_px) {
        overlay->drawn_left_px = left_px;
    }
    if (right_px > overlay->drawn_right_px) {
        overlay->drawn_right_px = right_px;
    }
}

static u32 drawnOffset(const Overlay* overlay) {
    return overlay->drawn_left_px / IMAGE_BLOCK_WIDTH_PX * IMAGE_BLOCK_BYTES;
}

static u32 drawnSize(const Overlay* overlay) {
    return (overlay->drawn_right_px - overlay->drawn_left_px) / IMAGE_BLOCK_WIDTH_PX *
           IMAGE_BLOCK_BYTES;
}

void overlayBeginFrame(Overlay* overlay) {
    waitForFreeImage(overlay);
    if (overlay->presented) {
        const u32 last_image =
            (overlay->next_image + overlay->image_count - 1) % overlay->image_count;
        const u8* last_pixels = overlay->images + last_image * IMAGE_SIZE_BYTES;
        for (u32 row = 0; row < IMAGE_SIZE_BYTES; row += BLOCK_ROW_BYTES) {
            const u32 offset = row + drawnOffset(overlay);
            memcpy(overlay->pixels + offset, last_pixels + offset, drawnSize(overlay));
        }
    }
}

Result overlayUpdate(Overlay* overlay) {
    for (u32 row = 0; row < IMAGE_SIZE_BYTES; row += BLOCK_ROW_BYTES) {
        armDCacheFlush(overlay->pixels + row + drawnOffset(overlay), drawnSize(overlay));
    }
    Result rc = presentImage(&overlay->client, overlay->next_image);
    for (u32 i = 1; i < PRESENT_ATTEMPTS && rc == RESULT_PRESENT_REFUSED; i++) {
        u64 free_slots = 0;
        const Result slots_rc = getFreeSlots(&overlay->client, &free_slots);
        TRACE("overlay: image %u refused, free slots 0x%llx, rc=0x%08x",
              (unsigned)overlay->next_image, (unsigned long long)free_slots, (unsigned)slots_rc);
        svcSleepThread(REFRESH_NS);
        rc = presentImage(&overlay->client, overlay->next_image);
    }
    if (R_SUCCEEDED(rc)) {
        overlay->presented = true;
        overlay->next_image = (u8)((overlay->next_image + 1) % overlay->image_count);
        overlay->pixels = overlay->images + overlay->next_image * IMAGE_SIZE_BYTES;
    }
    return logFailure("present", rc);
}

Result overlayShow(Overlay* overlay) {
    u64 background_pid = 0;
    Result rc = logFailure("find background", findBackgroundProcess(&background_pid));
    // Present first, so that routing never shows a layer without an image.
    if (R_SUCCEEDED(rc)) {
        rc = overlayUpdate(overlay);
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("route screen0",
                        routeScreen(&overlay->routing, "screen0", background_pid));
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("route screen1",
                        routeScreen(&overlay->routing, "screen1", overlay->client_id));
    }
    if (R_SUCCEEDED(rc)) {
        rc = logFailure("enable routing", setRouting(&overlay->routing, ROUTING_ENABLED));
        overlay->routed = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) {
        TRACE("overlay: shown above pid %llu", (unsigned long long)background_pid);
    }
    return rc;
}

/* Teardown */

static void keepFirstFailure(Result* first, const char* step, Result rc) {
    (void)logFailure(step, rc);
    if (R_SUCCEEDED(*first)) {
        *first = rc;
    }
}

static void closeRouting(Overlay* overlay, Result* first) {
    if (overlay->routed) {
        keepFirstFailure(first, "disable routing",
                         setRouting(&overlay->routing, ROUTING_DISABLED));
        overlay->routed = false;
        // The screen changes at its next refresh, not during the call.
        svcSleepThread(2 * REFRESH_NS);
    }
    closeService(&overlay->routing);
    closeService(&overlay->routing_root);
}

static void closeLayer(Overlay* overlay, Result* first) {
    TipcService* client = &overlay->client;
    const u64 display = packName("overlay");
    if (overlay->layer_attached) {
        keepFirstFailure(first, "detach layer", detachLayer(client));
    }
    if (overlay->layer_selected) {
        keepFirstFailure(first, "clear layer selection",
                         clearLayerSelection(client, display, packName("default")));
    }
    if (overlay->layer_created) {
        keepFirstFailure(first, "destroy layer", destroyLayer(client));
    }
    if (overlay->display_open) {
        keepFirstFailure(first, "close display", closeDisplay(client, display));
    }
    if (overlay->notification_event != INVALID_HANDLE) {
        svcCloseHandle(overlay->notification_event);
    }
}

/* VI2 can refuse both releases while the display finishes with the image. */
static void releaseClientAndMemory(Overlay* overlay, Result* first) {
    bool client_open = overlay->client.session != INVALID_HANDLE;
    Result client_rc = 0;
    Result memory_rc = 0;
    for (u32 i = 0; i < RELEASE_ATTEMPTS && (client_open || overlay->memory_mapped); i++) {
        if (i > 0) {
            svcSleepThread(REFRESH_NS);
        }
        if (client_open) {
            client_rc = destroyClient(&overlay->display_admin, overlay->client_slot);
            client_open = R_FAILED(client_rc);
        }
        if (overlay->memory_mapped) {
            memory_rc = unmapMemory(&overlay->display_admin, overlay->memory_handle);
            overlay->memory_mapped = R_FAILED(memory_rc);
        }
    }
    keepFirstFailure(first, "destroy client", client_rc);
    keepFirstFailure(first, "unmap images", memory_rc);
}

Result overlayClose(Overlay* overlay) {
    Result first = 0;
    closeRouting(overlay, &first);
    closeLayer(overlay, &first);
    releaseClientAndMemory(overlay, &first);
    if (overlay->process_bound) {
        keepFirstFailure(&first, "unbind process", unbindProcess(&overlay->display_admin));
    }
    closeService(&overlay->client);
    closeService(&overlay->display_admin);
    closeService(&overlay->display_root);
    // While the display may still read the images, leaking them is the safe choice.
    if (!overlay->memory_mapped) {
        loanClose(overlay->images);
    }
    *overlay = (Overlay){0};
    return first;
}
