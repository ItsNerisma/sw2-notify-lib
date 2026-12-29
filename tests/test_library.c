/* Runs homebrew that use the library against a fake console:
 *     test_library <instance1.so> ... <instance5.so> <font> <output folder>
 * The five files are copies, so that each homebrew has its own variables. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <string.h>

#include "check.h"
#include "hen.h"
#include "overlay.h"
#include "protocol.h"
#include "touch.h"
#include "ultrahand.h"

#define STEP_MS 100u
#define REFRESH_MS 17u
#define COUNT 5u

typedef struct {
    u64 pid;  // Zero when it does not run.
    bool is_nro;  // It publishes no service.
    void (*start)(void);
    void (*step)(void);
    void (*exit)(void);
    NotifyId (*send)(const Notification*);
    bool (*change)(NotifyId, const Notification*);
    NotifyState (*get_state)(NotifyId);
    void (*close)(NotifyId);
    bool (*set_defaults)(const Notification*);
    bool (*serve)(const void*, void*);
    bool (*is_idle)(void);
} Instance;

static Instance g_instances[COUNT];
static u32 g_current;
static u64 g_now_ms = 1000;
static bool g_ultrahand;
static u32 g_relayed;
static u32 g_sessions;
static u32 g_searches;
static u8* g_font;
/* The display, which one overlay at a time can hold. */
static Overlay* g_display;
static bool g_visible;
static bool g_frame_begun;
/* When set, saves each frame there. */
static const char* g_film_folder;
static u32 g_film_frames;

/* Where a finger comes down next, unless x is 0. */
static u32 g_press_x_px;
static u32 g_press_y_px;
static bool g_touch_open;

static void checkFrame(void);
static void saveScreen(const char* folder, const char* name);
static u64 g_display_pid;

static const u8* getShownPixels(void) {
    return g_display->images + (g_display->next_image ^ 1) * IMAGE_SIZE_BYTES;
}

/* Console */

u64 armGetSystemTick(void) {
    return g_now_ms * 1000000u;
}
bool envIsNso(void) {
    return !g_instances[g_current].is_nro;
}
Result svcGetProcessId(u64* out_pid, Handle process) {
    (void)process;
    *out_pid = g_instances[g_current].pid;
    return 0;
}
void serviceClose(Service* service) {
    (void)service;
    g_sessions--;
}
Result fakeDispatch(Service* service, u32 command, const void* in, size_t in_size, void* out) {
    CHECK(command == PROTOCOL_COMMAND && in_size == 64);
    for (u32 i = 0; i < COUNT; i++) {
        if (g_instances[i].pid == service->pid && service->pid != 0) {
            return g_instances[i].serve(in, out) ? 0 : 1;
        }
    }
    return 2;
}
Result plInitialize(int type) {
    (void)type;
    return 0;
}
void plExit(void) {}
Result plGetSharedFontByType(PlFontData* out_font, PlSharedFontType type) {
    (void)type;
    out_font->address = g_font;
    return 0;
}
void logLine(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    printf("%6llu pid %llu: ", (unsigned long long)g_now_ms,
           (unsigned long long)g_instances[g_current].pid);
    vprintf(format, arguments);
    putchar('\n');
    va_end(arguments);
}
bool henIsUltrahandRunning(void) {
    return g_ultrahand;
}
Result henFindFirstPlugin(HenAcceptPlugin accept, Service* out_session, HenPlugin* out_plugin) {
    g_searches++;
    for (u64 pid = 1; pid < 100; pid++) {
        for (u32 i = 0; i < COUNT; i++) {
            Service session = {pid};
            if (g_instances[i].pid == pid && !g_instances[i].is_nro && accept(&session)) {
                g_sessions++;
                *out_session = session;
                *out_plugin = (HenPlugin){.pid = pid};
                return 0;
            }
        }
    }
    return MAKERESULT(Module_Libnx, LibnxError_NotFound);
}
Result henReopenPlugin(const HenPlugin* plugin, HenAcceptPlugin accept, Service* out_session) {
    Service session = {plugin->pid};
    if (!accept(&session)) {
        return MAKERESULT(Module_Libnx, LibnxError_NotFound);
    }
    g_sessions++;
    *out_session = session;
    return 0;
}
Result ultrahandNotify(const NotifyContent* content, u32 duration_ms) {
    CHECK(content->text[0] != '\0' && duration_ms >= 500);
    g_relayed++;
    return 0;
}
Result overlayOpen(Overlay* overlay, size_t extra_size) {
    if (g_ultrahand || g_display != NULL) {
        return OVERLAY_RESULT_BUSY;
    }
    g_display = overlay;
    g_display_pid = g_instances[g_current].pid;
    overlay->images = calloc(1, 2 * IMAGE_SIZE_BYTES + extra_size);
    overlay->extra = overlay->images + 2 * IMAGE_SIZE_BYTES;
    memset(overlay->extra, 0x55, extra_size);
    overlay->pixels = overlay->images;
    return 0;
}
void overlayDrawOn(Overlay* overlay, u32 left_px, u32 right_px) {
    CHECK(overlay == g_display && !g_frame_begun && left_px < right_px &&
          right_px <= IMAGE_WIDTH_PX);
    if (overlay->drawn_right_px == 0 || left_px < overlay->drawn_left_px) {
        overlay->drawn_left_px = left_px;
    }
    if (right_px > overlay->drawn_right_px) {
        overlay->drawn_right_px = right_px;
    }
}
bool touchOpen(void) {
    CHECK(!g_touch_open);
    g_touch_open = true;
    return true;
}
void touchClose(void) {
    CHECK(g_touch_open);
    g_touch_open = false;
}
bool touchFindPress(TouchBuffer* buffer, u32* out_x_px, u32* out_y_px) {
    CHECK(g_touch_open);
    memset(buffer, 0x55, sizeof(*buffer));
    if (g_press_x_px == 0) {
        return false;
    }
    *out_x_px = g_press_x_px;
    *out_y_px = g_press_y_px;
    g_press_x_px = 0;
    return true;
}
/* As in overlay.c: the other copy holds garbage until overlayBeginFrame. */
void overlayBeginFrame(Overlay* overlay) {
    CHECK(overlay == g_display && !g_frame_begun);
    g_frame_begun = true;
    g_now_ms += REFRESH_MS;
    if (overlay->presented) {
        memcpy(overlay->pixels, getShownPixels(), IMAGE_SIZE_BYTES);
    }
}
Result overlayUpdate(Overlay* overlay) {
    CHECK(overlay == g_display && g_frame_begun);
    g_frame_begun = false;
    g_visible = true;
    overlay->presented = true;
    overlay->next_image ^= 1;
    overlay->pixels = overlay->images + overlay->next_image * IMAGE_SIZE_BYTES;
    memset(overlay->pixels, 0x55, IMAGE_SIZE_BYTES);
    checkFrame();
    if (g_film_folder != NULL) {
        char name[32];
        snprintf(name, sizeof(name), "film%03u", g_film_frames++);
        saveScreen(g_film_folder, name);
    }
    return 0;
}
Result overlayShow(Overlay* overlay) {
    CHECK(!g_visible);
    return overlayUpdate(overlay);
}
Result overlayClose(Overlay* overlay) {
    CHECK(overlay == g_display);
    free(overlay->images);
    memset(overlay, 0, sizeof(*overlay));
    g_display = NULL;
    g_visible = false;
    return 0;
}

/* Test */

static void* findFunction(void* library, const char* name) {
    void* function = dlsym(library, name);
    CHECK(function != NULL);
    return function;
}

static void loadInstance(u32 index, const char* path) {
    void* library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (library == NULL) {
        fprintf(stderr, "%s\n", dlerror());
        exit(1);
    }
    Instance* instance = &g_instances[index];
    *(void**)&instance->start = findFunction(library, "instanceStart");
    *(void**)&instance->step = findFunction(library, "instanceStep");
    *(void**)&instance->exit = findFunction(library, "instanceExit");
    *(void**)&instance->send = findFunction(library, "instanceSend");
    *(void**)&instance->change = findFunction(library, "instanceChange");
    *(void**)&instance->get_state = findFunction(library, "instanceGetState");
    *(void**)&instance->close = findFunction(library, "instanceClose");
    *(void**)&instance->set_defaults = findFunction(library, "instanceSetDefaults");
    *(void**)&instance->serve = findFunction(library, "instanceServe");
    *(void**)&instance->is_idle = findFunction(library, "instanceIsIdle");
}

static void start(u32 index, u64 pid) {
    g_current = index;
    g_instances[index].pid = pid;
    g_instances[index].start();
}

static void run(u32 duration_ms) {
    // Animations advance the clock too.
    const u64 end_ms = g_now_ms + duration_ms;
    while (g_now_ms < end_ms) {
        g_now_ms += STEP_MS;
        for (g_current = 0; g_current < COUNT; g_current++) {
            if (g_instances[g_current].pid != 0) {
                g_instances[g_current].step();
            }
        }
    }
}

static void send(u32 index, const char* text, u32 duration_ms) {
    static u8 icon[64 * 64 * 4];
    for (size_t i = 0; i < sizeof(icon); i += 4) {
        const u8 color[4] = {index == 0 ? 0x3D : 0xF4, 0xA5, index == 0 ? 0xF4 : 0x3D, 0xFF};
        memcpy(icon + i, color, 4);
    }
    const Notification notification = {.title = index == 0 ? "Démo 1" : "Démo 2",
                         .text = text,
                         .icon_rgba = icon,
                         .icon_size_px = 64,
                         .duration_ms = duration_ms};
    g_current = index;
    CHECK(g_instances[index].send(&notification) != 0);
}

static u32 g_screen[IMAGE_HEIGHT_PX][IMAGE_WIDTH_PX];

/* Copies the visible image to g_screen, row by row. */
static void readScreen(void) {
    static u32 single[IMAGE_SIZE_BYTES / 4];
    static u32 offsets[IMAGE_HEIGHT_PX][IMAGE_WIDTH_PX];
    if (offsets[0][1] == 0) {
        for (u32 y = 0; y < IMAGE_HEIGHT_PX; y++) {
            for (u32 x = 0; x < IMAGE_WIDTH_PX; x++) {
                offsets[y][x] = y * IMAGE_WIDTH_PX + x;
            }
        }
        const ImageSource source = {&offsets[0][0], IMAGE_WIDTH_PX, IMAGE_WIDTH_PX,
                                    IMAGE_HEIGHT_PX};
        imageWrite((u8*)single, (ImageArea){0, 0, IMAGE_WIDTH_PX, IMAGE_HEIGHT_PX}, &source, 0, 0,
                   IMAGE_OPAQUE);
    }
    const u8* shown = getShownPixels();
    for (size_t i = 0; i < IMAGE_SIZE_BYTES / 4; i++) {
        memcpy(&g_screen[single[i] / IMAGE_WIDTH_PX][single[i] % IMAGE_WIDTH_PX], shown + i * 4,
               4);
    }
}

/* Cards never lose a pixel outside what overlayDrawOn declared. */
static void checkFrame(void) {
    readScreen();
    for (u32 y = 0; y < IMAGE_HEIGHT_PX; y++) {
        for (u32 x = 0; x < IMAGE_WIDTH_PX; x++) {
            CHECK((x >= g_display->drawn_left_px && x < g_display->drawn_right_px) ||
                  g_screen[y][x] == 0);
        }
    }
}

/* Counts the cards that cross a column of pixels, and checks that the margins are empty. */
static u32 countCardsAt(u32 x_px) {
    if (!g_visible) {
        return 0;
    }
    readScreen();
    u32 cards = 0;
    bool inside = false;
    for (u32 y = 0; y < IMAGE_HEIGHT_PX; y++) {
        const bool filled = g_screen[y][x_px] != 0;
        cards += filled && !inside;
        inside = filled;
        for (u32 x = 0; x < IMAGE_WIDTH_PX; x++) {
            CHECK((x >= 16 && x < 1264 && y >= 16 && y < 704) || g_screen[y][x] == 0);
        }
    }
    return cards;
}

/* In the right column, where even the narrowest card has pixels. */
#define RIGHT_X_PX 1220u
#define LEFT_X_PX 60u
#define CENTER_X_PX 640u

static u32 countCards(void) {
    return countCardsAt(RIGHT_X_PX);
}

/* Returns the width of the card at this point, at the height of its middle. */
static u32 measureWidth(u32 x_px, u32 y_px) {
    readScreen();
    CHECK(g_screen[y_px][x_px] != 0);
    u32 left_px = x_px, right_px = x_px;
    while (left_px > 0 && g_screen[y_px][left_px - 1] != 0) {
        left_px--;
    }
    while (right_px < IMAGE_WIDTH_PX && g_screen[y_px][right_px] != 0) {
        right_px++;
    }
    return right_px - left_px;
}

static NotifyId sendCard(u32 index, Notification notification) {
    g_current = index;
    const NotifyId id = g_instances[index].send(&notification);
    CHECK(id != 0);
    return id;
}

static bool change(u32 index, NotifyId id, Notification notification) {
    g_current = index;
    return g_instances[index].change(id, &notification);
}

static NotifyState stateOf(u32 index, NotifyId id) {
    g_current = index;
    return g_instances[index].get_state(id);
}

static void saveScreen(const char* folder, const char* name) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.raw", folder, name);
    FILE* file = fopen(path, "wb");
    CHECK(file != NULL && g_visible);
    CHECK(fwrite(getShownPixels(), IMAGE_SIZE_BYTES, 1, file) == 1);
    fclose(file);
}

static void checkIdle(void) {
    CHECK(countCards() == 0 && g_display == NULL && g_sessions == 0 && !g_touch_open);
    for (u32 i = 0; i < COUNT; i++) {
        CHECK(g_instances[i].pid == 0 || g_instances[i].is_idle());
    }
}

int main(int argc, char** argv) {
    CHECK(argc == COUNT + 3);
    FILE* font = fopen(argv[1 + COUNT], "rb");
    CHECK(font != NULL);
    g_font = calloc(1, 16u << 20);
    CHECK(fread(g_font, 1, 16u << 20, font) > 0);
    fclose(font);
    for (u32 i = 0; i < COUNT; i++) {
        loadInstance(i, argv[1 + i]);
    }
    start(0, 10);
    start(1, 11);

    puts("-- cards of both homebrew pile up on one display");
    g_film_folder = argv[2 + COUNT];
    send(0, "Notification 1", 3000);
    run(500);
    send(1, "Notification 2\nsur deux lignes", 3000);
    run(500);
    send(0, "Notification 3", 3000);
    run(500);
    CHECK(countCards() == 3 && g_display_pid == 10);
    saveScreen(argv[2 + COUNT], "stack");
    run(2000);
    CHECK(countCards() == 2);
    saveScreen(argv[2 + COUNT], "moved");
    run(3000);
    checkIdle();
    g_film_folder = NULL;

    puts("-- more cards than the screen holds");
    for (u32 i = 0; i < 6; i++) {
        send(0, "Bleue", 4000);
        send(1, "Orange", 4000);
        g_now_ms++;
    }
    run(2500);
    CHECK(countCards() == 8);
    run(5000);
    CHECK(countCards() == 4);
    run(5000);
    checkIdle();

    puts("-- all positions, from both homebrew");
    NotifyId ids[6];
    for (u32 i = 0; i < 6; i++) {
        ids[i] = sendCard(i % 2, (Notification){.title = "Position",
                                          .text = i < 3 ? "En haut" : "En bas\nsur deux lignes",
                                          .duration_ms = 5000,
                                          .position =
                                              (NotifyPosition)(NotifyPosition_TopRight + i)});
    }
    send(0, "Seconde", 5000);
    (void)sendCard(1, (Notification){.text = "Au-dessus",
                               .duration_ms = 5000,
                               .position = NotifyPosition_BottomCenter});
    run(2500);
    CHECK(countCards() == 3 && countCardsAt(LEFT_X_PX) == 2 && countCardsAt(CENTER_X_PX) == 3);
    CHECK(g_screen[20][1000] == 0 && g_screen[60][LEFT_X_PX] != 0 &&
          g_screen[660][LEFT_X_PX] != 0 && g_screen[360][LEFT_X_PX] == 0);
    saveScreen(argv[2 + COUNT], "positions");
    // Closed by the code, then by a finger: the others take the free place.
    g_current = 1;
    g_instances[1].close(ids[5]);
    run(500);
    CHECK(countCardsAt(CENTER_X_PX) == 2 && g_screen[690][CENTER_X_PX] != 0);
    CHECK(!change(1, ids[5], (Notification){.text = "Trop tard"}));
    g_press_x_px = LEFT_X_PX;
    g_press_y_px = 360;  // Between the two cards.
    run(300);
    CHECK(countCardsAt(LEFT_X_PX) == 2);
    g_press_x_px = LEFT_X_PX;
    g_press_y_px = 60;
    run(500);
    CHECK(countCardsAt(LEFT_X_PX) == 1 && g_screen[60][LEFT_X_PX] == 0);
    CHECK(!change(1, ids[1], (Notification){.text = "Trop tard"}));
    run(5000);
    checkIdle();

    puts("-- the width follows the content");
    (void)sendCard(0, (Notification){.text = "OK"});
    run(500);
    CHECK(measureWidth(RIGHT_X_PX, 40) < 100);
    (void)sendCard(0, (Notification){.text = "Un texte bien plus long que la largeur demandée",
                               .max_width_px = 203,
                               .position = NotifyPosition_TopLeft});
    (void)sendCard(0, (Notification){.text = "Un texte bien plus long que la largeur possible ici",
                               .position = NotifyPosition_TopCenter});
    run(1000);
    CHECK(measureWidth(LEFT_X_PX, 60) <= 200 && measureWidth(LEFT_X_PX, 60) > 160);
    CHECK(measureWidth(CENTER_X_PX, 60) <= 368 && measureWidth(CENTER_X_PX, 60) > 300);
    run(4000);
    checkIdle();

    puts("-- a card shows a progress, for longer than its duration");
    g_film_folder = argv[2 + COUNT];
    for (u32 remote = 0; remote < 2; remote++) {
        // A card after it moves when the last update adds a line.
        const NotifyId id = sendCard(
            remote, (Notification){.title = "Envoi", .text = "0 %", .progress_total = 10,
                            .duration_ms = 2000});
        send(1, "Suivante", 10000);
        run(600);
        for (u32 i = 1; i <= 10; i++) {
            run(200);
            CHECK(change(remote, id, (Notification){.title = "Envoi", .text = "En cours",
                                             .progress = i, .progress_total = 10,
                                             .duration_ms = 1000}));
            CHECK(countCards() == 2 && measureWidth(RIGHT_X_PX, 60) == 432);
        }
        CHECK(change(remote, id, (Notification){.title = "Envoi", .text = "Fichier\nreçu\nici",
                                         .type = NotifyType_Success, .duration_ms = 1500}));
        run(1000);
        CHECK(countCards() == 2 && measureWidth(RIGHT_X_PX, 60) < 300);
        CHECK(g_screen[130][RIGHT_X_PX] != 0);
        run(1500);
        CHECK(countCards() == 1 && !change(remote, id, (Notification){.text = "Trop tard"}));
        run(9000);
        checkIdle();
    }
    g_film_folder = NULL;

    puts("-- the state of a card, drawn by its homebrew or by another");
    for (u32 i = 0; i < 2; i++) {
        const Notification notification = {.text = "État", .duration_ms = 1000};
        const NotifyId timed_out = sendCard(i, notification);
        CHECK(stateOf(i, timed_out) == NotifyState_Waiting && stateOf(i, 0) == NotifyState_Ended);
        run(500);
        CHECK(stateOf(i, timed_out) == NotifyState_Visible);
        run(1500);
        CHECK(stateOf(i, timed_out) == NotifyState_Ended);

        const NotifyId closed = sendCard(i, notification);
        run(500);
        g_current = i;
        g_instances[i].close(closed);
        CHECK(stateOf(i, closed) == NotifyState_Ended && closed != timed_out);
        run(500);

        const NotifyId touched = sendCard(i, notification);
        run(400);
        CHECK(stateOf(i, touched) == NotifyState_Visible);
        g_press_x_px = RIGHT_X_PX;
        g_press_y_px = 40;
        run(300);
        CHECK(stateOf(i, touched) == NotifyState_Ended);
        run(1500);
        checkIdle();
    }

    puts("-- defaults, and a card that ignores the finger");
    g_current = 0;
    CHECK(g_instances[0].set_defaults(&(Notification){.title = "Appli", .duration_ms = 6000,
                                               .position = NotifyPosition_BottomLeft}));
    (void)sendCard(0, (Notification){.text = "Avec titre", .ignore_touch = true});
    (void)sendCard(0, (Notification){.title = "", .text = "Sans titre",
                               .position = NotifyPosition_TopRight});
    run(4000);
    CHECK(countCardsAt(LEFT_X_PX) == 1 && g_screen[690][LEFT_X_PX] != 0 && countCards() == 1);
    CHECK(g_screen[630][LEFT_X_PX] != 0 && g_screen[80][RIGHT_X_PX] == 0);  // 77 and 56 high.
    g_press_x_px = LEFT_X_PX;
    g_press_y_px = 660;
    run(300);
    CHECK(countCardsAt(LEFT_X_PX) == 1);
    run(3000);
    checkIdle();
    CHECK(g_instances[0].set_defaults(NULL));

    puts("-- a homebrew crashes while it sends its card");
    send(0, "Reste", 1000);
    Request request = {.action = Action_Ask, .id = 1, .owner_pid = 99};
    request.ask.arrival_ms = g_now_ms;
    request.ask.remaining_ms = 1000;
    Reply reply;
    CHECK(g_instances[0].serve(&request, &reply) && reply.state == StackState_Receiving);
    run(1000);
    CHECK(!g_instances[0].is_idle());
    run(4000);
    checkIdle();

    puts("-- the leader is killed");
    send(0, "Disparaît", 5000);
    send(1, "Revient", 5000);
    run(1000);
    CHECK(countCards() == 2 && g_display_pid == 10);
    g_instances[0].pid = 0;
    free(g_display->images);  // The console releases what a dead process held.
    g_display = NULL;
    g_visible = false;
    g_touch_open = false;
    run(500);
    CHECK(countCards() == 1 && g_display_pid == 11);
    run(3000);
    CHECK(countCards() == 1);
    run(1500);
    checkIdle();

    puts("-- a homebrew exits while the leader shows its card");
    start(2, 12);
    send(1, "Chef", 2000);
    send(2, "Reste", 4000);
    run(1000);
    CHECK(countCards() == 2 && g_display_pid == 11);
    g_current = 2;
    g_instances[2].exit();
    g_instances[2].pid = 0;
    run(2000);
    CHECK(countCards() == 1);
    run(2000);
    checkIdle();

    puts("-- the leader exits");
    start(2, 13);
    send(1, "Chef", 4000);
    send(2, "Continue", 4000);
    run(1000);
    CHECK(countCards() == 2 && g_display_pid == 11);
    g_current = 1;
    g_instances[1].exit();
    g_instances[1].pid = 0;
    CHECK(g_display == NULL);
    run(300);
    CHECK(countCards() == 1 && g_display_pid == 13);
    run(4000);
    checkIdle();

    puts("-- Ultrahand holds the display");
    g_ultrahand = true;
    for (u32 i = 0; i < 4; i++) {
        send(2, "Relais", 2000);
    }
    run(500);
    CHECK(g_relayed == 4 && g_display == NULL);
    // Each notification is written once, whatever its homebrew does next.
    const NotifyId relayed = sendCard(2, (Notification){.text = "Envoi", .progress_total = 10});
    run(300);
    CHECK(g_relayed == 5 && stateOf(2, relayed) == NotifyState_Ended);
    for (u32 i = 1; i <= 10; i++) {
        CHECK(!change(2, relayed,
                      (Notification){.text = "Envoi", .progress = i, .progress_total = 10}));
        run(100);
    }
    g_instances[2].close(relayed);
    run(300);
    CHECK(g_relayed == 5);
    g_ultrahand = false;
    run(3000);
    send(2, "De retour", 1000);
    run(500);
    CHECK(countCards() == 1);
    run(2000);
    checkIdle();

    puts("-- an NRO searches once, then only when what it found is wrong");
    g_current = 2;
    g_instances[2].exit();
    g_instances[2].pid = 0;
    g_instances[3].is_nro = true;
    g_searches = 0;
    start(3, 20);
    CHECK(g_searches == 1 && g_sessions == 0);
    for (u32 i = 0; i < 2; i++) {
        send(3, "Seul", 1000);
        run(500);
        CHECK(countCards() == 1 && g_display_pid == 20);
        run(2000);
        checkIdle();
    }
    CHECK(g_searches == 1);
    // A plugin starts and holds the display: the NRO finds it, and its card goes there.
    start(4, 21);
    send(4, "Chef", 3000);
    run(500);
    g_searches = 0;
    send(3, "Chez le chef", 1000);
    run(800);
    CHECK(countCards() == 2 && g_display_pid == 21 && g_searches == 1);
    run(4000);
    checkIdle();
    send(3, "Encore", 1000);
    run(500);
    CHECK(countCards() == 1 && g_display_pid == 21 && g_searches == 1);
    run(2000);
    checkIdle();
    // The plugin exits: the NRO is alone again.
    g_current = 4;
    g_instances[4].exit();
    g_instances[4].pid = 0;
    send(3, "Seul", 1000);
    run(500);
    CHECK(countCards() == 1 && g_display_pid == 20 && g_searches == 2);
    run(2000);
    checkIdle();
    puts("library ok");
    return 0;
}
