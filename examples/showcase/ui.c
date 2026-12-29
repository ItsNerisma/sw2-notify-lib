#include "ui.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#define MAX_FONTS 4u
#define SAMPLE_ICON_PX 64

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

/* Layout, in pixels */

#define MARGIN 40
#define PANEL_TOP 108
#define PANEL_HEIGHT 456
#define PANEL_RADIUS 20
#define ROWS_WIDTH 640
#define ROWS_PADDING 12
#define ROW_HEIGHT 48
#define VALUE_LEFT (MARGIN + 260)
#define VALUE_WIDTH (MARGIN + ROWS_WIDTH - ROWS_PADDING - VALUE_LEFT)
#define ARROW_WIDTH 48
#define SIDE_LEFT (MARGIN + ROWS_WIDTH + 20)
#define SIDE_WIDTH ((int)UI_WIDTH_PX - MARGIN - SIDE_LEFT)
#define MAP_LEFT (SIDE_LEFT + 20)
#define MAP_TOP (PANEL_TOP + 20)
#define MAP_WIDTH 208
#define MAP_HEIGHT 117
#define CODE_TOP (MAP_TOP + MAP_HEIGHT + 20)
#define CODE_LINE 21
#define BUTTON_TOP 584
#define BUTTON_HEIGHT 64
#define BUTTON_GAP 16
#define BUTTON_WIDTH (((int)UI_WIDTH_PX - 2 * MARGIN - 4 * BUTTON_GAP) / 5)

_Static_assert(ROWS_PADDING * 2 + ROW_HEIGHT * UiRow_Count <= PANEL_HEIGHT, "all rows fit");

/* 0xRRGGBB */
#define BACKGROUND 0x0B0E17
#define PANEL 0x141826
#define PANEL_BORDER 0x2A3350
#define SELECTED 0x26304F
#define CODE_BACKGROUND 0x0E111C
#define TEXT 0xFFFFFF
#define DIM_TEXT 0xACB6D0
#define ACCENT 0x7D9BFF

/* Options */

typedef struct {
    const char* label;
    const char* help;
    const char* names[8];
    uint32_t count;
} Row;

static const uint32_t DURATIONS_MS[] = {0, 1000, 2000, 5000, 10000};
static const uint32_t WIDTHS_PX[] = {0, 160, 240, 320, 368};
static const char* const TEXTS[] = {
    "File received",
    "First line\nSecond line",
    "A longer text wraps by itself, and the card gets taller, up to four lines",
    "**photos.zip** was *copied*",
    "ダウンロードが完了しました",
    "OK",
};

#define STYLED_TEXT 3u  // In TEXTS.

static const Row ROWS[UiRow_Count] = {
    [UiRow_Position] = {"Position",
                        "Cards of the same position pile up, starting from the edge.",
                        {"Top right", "Top left", "Top center", "Bottom right", "Bottom left",
                         "Bottom center"},
                        6},
    [UiRow_Type] = {"Type",
                    "A color, and a symbol when there is no image.",
                    {"Plain", "Success", "Error", "Warning", "Info"},
                    5},
    [UiRow_Icon] = {"Icon",
                    "Any square image. An NRO can also use its own icon.",
                    {"None", "Icon of this NRO", "An image"},
                    3},
    [UiRow_Title] = {"Title", "A small line above the text.", {"With a title", "None"}, 2},
    [UiRow_Text] = {"Text",
                    "The card is as small as its text allows.",
                    {"Short", "Two lines", "Long", "Bold and italic", "Japanese", "Tiny"},
                    6},
    [UiRow_Duration] = {"Duration",
                        "From 1 to 10 seconds.",
                        {"Default (3 s)", "1 s", "2 s", "5 s", "10 s"},
                        5},
    [UiRow_Width] = {"Maximum width",
                     "Longer lines wrap. Try it with the long text.",
                     {"Default (432 px)", "160 px", "240 px", "320 px", "368 px"},
                     5},
    [UiRow_Colors] = {"Colors",
                      "A background and a text color are enough for a theme.",
                      {"Midnight blue", "Light", "Black and gold", "Rose"},
                      4},
    [UiRow_Touch] = {"Touch",
                     "Touch a card to close it. What is behind it gets the touch too.",
                     {"Closes the card", "Ignored"},
                     2},
};
_Static_assert(COUNT_OF(DURATIONS_MS) == 5 && COUNT_OF(WIDTHS_PX) == 5 && COUNT_OF(TEXTS) == 6,
               "one value per name");

static const struct {
    uint32_t background;
    uint32_t text;
} THEMES[] = {{0, 0}, {0xF5F5FA, 0x1E1E28}, {0x000000, 0xF2C14E}, {0x4A1530, 0xFFE3EE}};

static const struct {
    char key;
    const char* label;
    uint32_t color;
} BUTTONS[] = {
    [UiAction_Send] = {'A', "Send", 0x2EA06B},
    [UiAction_Everywhere] = {'B', "Everywhere", 0xD64555},
    [UiAction_Upload] = {'X', "Fake upload", 0x3B82E6},
    [UiAction_Close] = {'Y', "Close last", 0xDB8A25},
    [UiAction_Quit] = {'+', "Quit", 0x6A78A6},
};

static uint32_t wrap(uint32_t value, int step, uint32_t count) {
    return (value + count + (uint32_t)step) % count;
}

void uiMove(Ui* ui, int step) {
    ui->row = (UiRow)wrap(ui->row, step, UiRow_Count);
}

void uiChange(Ui* ui, int step) {
    ui->choices[ui->row] = wrap(ui->choices[ui->row], step, ROWS[ui->row].count);
}

static bool isInside(int x, int y, int left, int top, int width, int height) {
    return x >= left && x < left + width && y >= top && y < top + height;
}

static int buttonLeft(uint32_t index) {
    return MARGIN + (int)index * (BUTTON_WIDTH + BUTTON_GAP);
}

UiAction uiTouch(Ui* ui, uint32_t x_px, uint32_t y_px) {
    const int x = (int)x_px, y = (int)y_px;
    ui->touch_x_px = x_px;
    ui->touch_y_px = y_px;
    for (uint32_t i = 0; i < COUNT_OF(BUTTONS); i++) {
        if (isInside(x, y, buttonLeft(i), BUTTON_TOP, BUTTON_WIDTH, BUTTON_HEIGHT)) {
            return (UiAction)i;
        }
    }
    const int top = PANEL_TOP + ROWS_PADDING;
    if (isInside(x, y, MARGIN, top, ROWS_WIDTH, ROW_HEIGHT * UiRow_Count)) {
        ui->row = (UiRow)((y - top) / ROW_HEIGHT);
        if (x >= VALUE_LEFT) {
            uiChange(ui, x < VALUE_LEFT + VALUE_WIDTH / 2 ? -1 : 1);
        }
    }
    return UiAction_None;
}

bool uiWantsNroIcon(const Ui* ui) {
    return ui->choices[UiRow_Icon] == 1;
}

/* A white heart on a gradient. */
static const uint8_t* getSampleIcon(void) {
    static uint8_t icon[SAMPLE_ICON_PX * SAMPLE_ICON_PX * 4];
    if (icon[3] != 0) {
        return icon;
    }
    for (int y = 0; y < SAMPLE_ICON_PX; y++) {
        for (int x = 0; x < SAMPLE_ICON_PX; x++) {
            const float u = ((float)x + 0.5f - SAMPLE_ICON_PX / 2) / 17;
            const float v = (SAMPLE_ICON_PX / 2 + 2 - (float)y - 0.5f) / 17;
            const float round = u * u + v * v - 1;
            const bool heart = round * round * round - u * u * v * v * v < 0;
            uint8_t* pixel = icon + (y * SAMPLE_ICON_PX + x) * 4;
            pixel[0] = heart ? 0xFF : (uint8_t)(0xFF - y);
            pixel[1] = heart ? 0xFF : (uint8_t)(0x50 + x / 2);
            pixel[2] = heart ? 0xFF : (uint8_t)(0x80 + y);
            pixel[3] = 0xFF;
        }
    }
    return icon;
}

Notification uiGetNotification(const Ui* ui) {
    const uint32_t* choices = ui->choices;
    Notification notification = {
        .title = choices[UiRow_Title] == 0 ? "My homebrew" : NULL,
        .text = TEXTS[choices[UiRow_Text]],
        .duration_ms = DURATIONS_MS[choices[UiRow_Duration]],
        .type = (NotifyType)choices[UiRow_Type],
        .position = (NotifyPosition)(NotifyPosition_TopRight + choices[UiRow_Position]),
        .max_width_px = WIDTHS_PX[choices[UiRow_Width]],
        .ignore_touch = choices[UiRow_Touch] != 0,
        .markdown = choices[UiRow_Text] == STYLED_TEXT,
    };
    if (choices[UiRow_Icon] == 2) {
        notification.icon_rgba = getSampleIcon();
        notification.icon_size_px = SAMPLE_ICON_PX;
    }
    if (choices[UiRow_Colors] != 0) {
        notification.colors.background = 0xFF000000u | THEMES[choices[UiRow_Colors]].background;
        notification.colors.text = 0xFF000000u | THEMES[choices[UiRow_Colors]].text;
    }
    return notification;
}

/* Drawing */

typedef struct {
    uint32_t* pixels;
    size_t stride_px;
} Canvas;

static stbtt_fontinfo g_fonts[MAX_FONTS];
static size_t g_font_count;

bool uiAddFont(const uint8_t* data) {
    const int offset = stbtt_GetFontOffsetForIndex(data, 0);
    if (g_font_count >= MAX_FONTS || offset < 0 ||
        !stbtt_InitFont(&g_fonts[g_font_count], data, offset)) {
        return false;
    }
    g_font_count++;
    return true;
}

static void blend(const Canvas* canvas, int x, int y, uint32_t rgb, float coverage) {
    if (x < 0 || y < 0 || x >= (int)UI_WIDTH_PX || y >= (int)UI_HEIGHT_PX || coverage <= 0) {
        return;
    }
    uint8_t* pixel = (uint8_t*)&canvas->pixels[(size_t)y * canvas->stride_px + (size_t)x];
    for (int i = 0; i < 3; i++) {
        const float target = (float)(rgb >> (16 - 8 * i) & 0xFF);
        pixel[i] = (uint8_t)((float)pixel[i] + (target - (float)pixel[i]) * coverage + 0.5f);
    }
    pixel[3] = 0xFF;
}

static void drawBox(const Canvas* canvas, int left, int top, int width, int height, float radius,
                    uint32_t rgb) {
    for (int y = 0; y < height; y++) {
        // How far the center of the pixel is inside the rounded part.
        const float from_y = radius - fminf((float)y + 0.5f, (float)(height - y) - 0.5f);
        for (int x = 0; x < width; x++) {
            const float from_x = radius - fminf((float)x + 0.5f, (float)(width - x) - 0.5f);
            float coverage = 1;
            if (from_x > 0 && from_y > 0) {
                coverage = fminf(
                    fmaxf(radius + 0.5f - sqrtf(from_x * from_x + from_y * from_y), 0), 1);
            }
            blend(canvas, left + x, top + y, rgb, coverage);
        }
    }
}

static void drawPanel(const Canvas* canvas, int left, int top, int width, int height, float radius,
                      uint32_t rgb, uint32_t border_rgb) {
    drawBox(canvas, left, top, width, height, radius, border_rgb);
    drawBox(canvas, left + 1, top + 1, width - 2, height - 2, radius - 1, rgb);
}

/* The showcase only draws its own texts, which are valid UTF-8. */
static int nextCharacter(const char** cursor) {
    const uint8_t* bytes = (const uint8_t*)*cursor;
    const int extra = bytes[0] >= 0xF0 ? 3 : bytes[0] >= 0xE0 ? 2 : bytes[0] >= 0xC0 ? 1 : 0;
    int character = extra == 0 ? bytes[0] : bytes[0] & (0x3F >> extra);
    for (int i = 1; i <= extra; i++) {
        character = character << 6 | (bytes[i] & 0x3F);
    }
    *cursor += extra + 1;
    return character;
}

static const stbtt_fontinfo* findFont(int character) {
    for (size_t i = 0; i < g_font_count; i++) {
        if (stbtt_FindGlyphIndex(&g_fonts[i], character) != 0) {
            return &g_fonts[i];
        }
    }
    return &g_fonts[0];
}

static float advanceOf(int character, float size) {
    const stbtt_fontinfo* font = findFont(character);
    int advance = 0, bearing = 0;
    stbtt_GetCodepointHMetrics(font, character, &advance, &bearing);
    return (float)advance * stbtt_ScaleForMappingEmToPixels(font, size);
}

static float measureText(const char* text, float size) {
    float width = 0;
    while (*text != '\0') {
        width += advanceOf(nextCharacter(&text), size);
    }
    return width;
}

/* Draws one line, centered vertically on middle. Returns where it ends. */
static float drawText(const Canvas* canvas, const char* text, float left, int middle, float size,
                      uint32_t rgb) {
    // Capital letters are about 0.72 em high.
    const int baseline = middle + (int)(size * 0.36f);
    while (g_font_count != 0 && *text != '\0') {
        const int character = nextCharacter(&text);
        const stbtt_fontinfo* font = findFont(character);
        const float scale = stbtt_ScaleForMappingEmToPixels(font, size);
        const float whole = floorf(left);
        int width = 0, height = 0, offset_x = 0, offset_y = 0;
        uint8_t* bitmap =
            stbtt_GetCodepointBitmapSubpixel(font, scale, scale, left - whole, 0, character, &width,
                                             &height, &offset_x, &offset_y);
        for (int i = 0; bitmap != NULL && i < width * height; i++) {
            blend(canvas, (int)whole + offset_x + i % width, baseline + offset_y + i / width, rgb,
                  (float)bitmap[i] / 255);
        }
        stbtt_FreeBitmap(bitmap, NULL);
        left += advanceOf(character, size);
    }
    return left;
}

static void drawCentered(const Canvas* canvas, const char* text, int center, int middle, float size,
                         uint32_t rgb) {
    drawText(canvas, text, (float)center - measureText(text, size) / 2, middle, size, rgb);
}

/* Breaks lines at spaces. No word is longer than 31 bytes. */
static void drawParagraph(const Canvas* canvas, const char* text, int left, int middle, int width,
                          float size, int line_height, uint32_t rgb) {
    const float space = advanceOf(' ', size);
    float pen = (float)left;
    while (*text != '\0') {
        char word[32];
        const size_t length = strcspn(text, " ");
        (void)snprintf(word, sizeof(word), "%.*s", length < 31 ? (int)length : 31, text);
        if (pen > (float)left && pen + measureText(word, size) > (float)(left + width)) {
            pen = (float)left;
            middle += line_height;
        }
        pen = drawText(canvas, word, pen, middle, size, rgb) + space;
        text += length;
        text += *text == ' ';
    }
}

static void drawArrow(const Canvas* canvas, int center_x, int center_y, int direction,
                      uint32_t rgb) {
    for (int y = -7; y <= 7; y++) {
        for (int x = -4; x <= 4; x++) {
            // Distance from the edges of a triangle that points in the direction.
            const float inside = (4 - (float)(x * direction)) * 0.87f - fabsf((float)y);
            blend(canvas, center_x + x, center_y + y, rgb, fminf(fmaxf(inside + 0.5f, 0), 1));
        }
    }
}

static void drawRows(const Ui* ui, const Canvas* canvas) {
    drawPanel(canvas, MARGIN, PANEL_TOP, ROWS_WIDTH, PANEL_HEIGHT, PANEL_RADIUS, PANEL,
              PANEL_BORDER);
    for (uint32_t i = 0; i < UiRow_Count; i++) {
        const int top = PANEL_TOP + ROWS_PADDING + (int)i * ROW_HEIGHT;
        const int middle = top + ROW_HEIGHT / 2;
        const bool selected = i == (uint32_t)ui->row;
        if (selected) {
            drawBox(canvas, MARGIN + ROWS_PADDING, top + 2, ROWS_WIDTH - 2 * ROWS_PADDING,
                    ROW_HEIGHT - 4, 12, SELECTED);
        }
        drawText(canvas, ROWS[i].label, MARGIN + 2 * ROWS_PADDING + 4, middle, 21,
                 selected ? TEXT : DIM_TEXT);
        drawCentered(canvas, ROWS[i].names[ui->choices[i]], VALUE_LEFT + VALUE_WIDTH / 2, middle,
                     21, TEXT);
        const uint32_t arrow_rgb = selected ? ACCENT : 0x4A5578;
        drawArrow(canvas, VALUE_LEFT + ARROW_WIDTH / 2, middle, -1, arrow_rgb);
        drawArrow(canvas, VALUE_LEFT + VALUE_WIDTH - ARROW_WIDTH / 2, middle, 1, arrow_rgb);
    }
}

/* A small screen that shows where the card goes. */
static void drawMap(const Ui* ui, const Canvas* canvas) {
    enum { CARD_WIDTH = 60, CARD_HEIGHT = 18, INSET = 8 };
    static const uint32_t type_rgb[] = {0x7D9BFF, 0x2EA06B, 0xD64555, 0xDB8A25, 0x3B82E6};
    drawPanel(canvas, MAP_LEFT, MAP_TOP, MAP_WIDTH, MAP_HEIGHT, 10, CODE_BACKGROUND, 0x4A5578);
    for (uint32_t i = 0; i < 6; i++) {
        const uint32_t column = i % 3;
        const int left = column == 0   ? MAP_LEFT + MAP_WIDTH - INSET - CARD_WIDTH
                         : column == 1 ? MAP_LEFT + INSET
                                       : MAP_LEFT + (MAP_WIDTH - CARD_WIDTH) / 2;
        const int top = i < 3 ? MAP_TOP + INSET : MAP_TOP + MAP_HEIGHT - INSET - CARD_HEIGHT;
        const bool chosen = i == ui->choices[UiRow_Position];
        drawBox(canvas, left, top, CARD_WIDTH, CARD_HEIGHT, 6,
                chosen ? type_rgb[ui->choices[UiRow_Type]] : 0x1D2336);
    }
}

typedef struct {
    const Canvas* canvas;
    int middle;
} CodeWriter;

static void writeCode(CodeWriter* writer, const char* format, ...) {
    char line[160];
    va_list arguments;
    va_start(arguments, format);
    (void)vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    drawText(writer->canvas, line, SIDE_LEFT + 20 + (line[0] == '.' ? 24 : 0), writer->middle, 16,
             line[0] == '.' ? 0xC5D0F0 : ACCENT);
    writer->middle += CODE_LINE;
}

/* Shortens a long text and shows its line breaks as in C. */
static void quoteText(const char* text, char* out, size_t size) {
    size_t used = 0;
    while (*text != '\0' && used + 8 < size) {
        const char* start = text;
        if (nextCharacter(&text) == '\n') {
            out[used++] = '\\';
            out[used++] = 'n';
        } else {
            memcpy(out + used, start, (size_t)(text - start));
            used += (size_t)(text - start);
        }
    }
    (void)snprintf(out + used, size - used, "%s", *text != '\0' ? "..." : "");
}

/* The call that sends the same notification, without the fields left at zero. */
static void drawCode(const Ui* ui, const Canvas* canvas) {
    static const char* const positions[] = {"TopRight",    "TopLeft",    "TopCenter",
                                            "BottomRight", "BottomLeft", "BottomCenter"};
    static const char* const types[] = {"Plain", "Success", "Error", "Warning", "Info"};
    drawBox(canvas, SIDE_LEFT + 1, CODE_TOP, SIDE_WIDTH - 2,
            PANEL_TOP + PANEL_HEIGHT - CODE_TOP - 1, PANEL_RADIUS - 1, CODE_BACKGROUND);

    const Notification notification = uiGetNotification(ui);
    char text[56];
    quoteText(notification.text, text, sizeof(text));
    CodeWriter writer = {canvas, CODE_TOP + 22};
    if (uiWantsNroIcon(ui)) {
        writeCode(&writer, "notifyUseNroIcon();  // Once");
    }
    writeCode(&writer, "notifyShow(&(Notification){");
    if (notification.title != NULL) {
        writeCode(&writer, ".title = \"%s\",", notification.title);
    }
    writeCode(&writer, ".text = \"%s\",", text);
    if (notification.markdown) {
        writeCode(&writer, ".markdown = true,");
    }
    if (notification.icon_rgba != NULL) {
        writeCode(&writer, ".icon_rgba = image, .icon_size_px = %d,", SAMPLE_ICON_PX);
    }
    if (notification.type != NotifyType_Plain) {
        writeCode(&writer, ".type = NotifyType_%s,", types[notification.type]);
    }
    if (notification.position != NotifyPosition_TopRight) {
        writeCode(&writer, ".position = NotifyPosition_%s,",
                  positions[notification.position - NotifyPosition_TopRight]);
    }
    if (notification.duration_ms != 0) {
        writeCode(&writer, ".duration_ms = %u,", (unsigned)notification.duration_ms);
    }
    if (notification.max_width_px != 0) {
        writeCode(&writer, ".max_width_px = %u,", (unsigned)notification.max_width_px);
    }
    if (notification.colors.background != 0) {
        const uint32_t back = notification.colors.background, front = notification.colors.text;
        writeCode(&writer, ".colors.background = NOTIFY_RGB(%u, %u, %u),", back >> 16 & 0xFFu,
                  back >> 8 & 0xFFu, back & 0xFFu);
        writeCode(&writer, ".colors.text = NOTIFY_RGB(%u, %u, %u),", front >> 16 & 0xFFu,
                  front >> 8 & 0xFFu, front & 0xFFu);
    }
    if (notification.ignore_touch) {
        writeCode(&writer, ".ignore_touch = true,");
    }
    writeCode(&writer, "});");
}

static void drawButtons(const Canvas* canvas) {
    for (uint32_t i = 0; i < COUNT_OF(BUTTONS); i++) {
        const int left = buttonLeft(i);
        const int middle = BUTTON_TOP + BUTTON_HEIGHT / 2;
        const char key[2] = {BUTTONS[i].key, '\0'};
        drawPanel(canvas, left, BUTTON_TOP, BUTTON_WIDTH, BUTTON_HEIGHT, 18, PANEL, PANEL_BORDER);
        drawBox(canvas, left + 16, middle - 16, 32, 32, 16, BUTTONS[i].color);
        drawCentered(canvas, key, left + 32, middle, 20, TEXT);
        drawText(canvas, BUTTONS[i].label, (float)(left + 62), middle, 21, TEXT);
    }
}

void uiDraw(const Ui* ui, uint32_t* pixels, size_t stride_px) {
    const Canvas canvas = {pixels, stride_px};
    drawBox(&canvas, 0, 0, (int)UI_WIDTH_PX, (int)UI_HEIGHT_PX, 0, BACKGROUND);
    drawText(&canvas, "sw2-notify-lib", MARGIN + 4, 44, 34, TEXT);
    drawText(&canvas, "Choose with the directions or your finger, then send", MARGIN + 4, 80, 18,
             DIM_TEXT);
    drawRows(ui, &canvas);
    drawPanel(&canvas, SIDE_LEFT, PANEL_TOP, SIDE_WIDTH, PANEL_HEIGHT, PANEL_RADIUS, PANEL,
              PANEL_BORDER);
    drawMap(ui, &canvas);
    const int help_left = MAP_LEFT + MAP_WIDTH + 20;
    drawText(&canvas, ROWS[ui->row].label, (float)help_left, MAP_TOP + 12, 21, TEXT);
    drawParagraph(&canvas, ROWS[ui->row].help, help_left, MAP_TOP + 42,
                  SIDE_LEFT + SIDE_WIDTH - 20 - help_left, 17, 23, DIM_TEXT);
    drawCode(ui, &canvas);
    drawButtons(&canvas);
    drawText(&canvas, ui->status, MARGIN + 4, 682, 17, DIM_TEXT);
    if (ui->touch_x_px != 0 || ui->touch_y_px != 0) {
        drawBox(&canvas, (int)ui->touch_x_px - 8, (int)ui->touch_y_px - 8, 16, 16, 8, ACCENT);
    }
}
