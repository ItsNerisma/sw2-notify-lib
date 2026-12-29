/* Draws the screen of the showcase on a PC and writes it as PPM images:
 *     showcase_preview <first.ppm> <second.ppm> <font> [fallback font...] */
#include <stdio.h>
#include <stdlib.h>

#include "check.h"
#include "ui.h"

static uint32_t g_pixels[UI_HEIGHT_PX][UI_WIDTH_PX];

static void save(const Ui* ui, const char* path) {
    uiDraw(ui, &g_pixels[0][0], UI_WIDTH_PX);
    FILE* output = fopen(path, "wb");
    CHECK(output != NULL);
    fprintf(output, "P6 %u %u 255\n", UI_WIDTH_PX, UI_HEIGHT_PX);
    for (uint32_t i = 0; i < UI_WIDTH_PX * UI_HEIGHT_PX; i++) {
        CHECK(fwrite(&g_pixels[i / UI_WIDTH_PX][i % UI_WIDTH_PX], 3, 1, output) == 1);
    }
    CHECK(fclose(output) == 0);
}

int main(int argc, char** argv) {
    CHECK(argc >= 4);
    for (int i = 3; i < argc; i++) {
        static uint8_t data[2][32u << 20];
        FILE* file = fopen(argv[i], "rb");
        CHECK(i - 3 < 2 && file != NULL && fread(data[i - 3], 1, sizeof(data[0]), file) > 0);
        fclose(file);
        CHECK(uiAddFont(data[i - 3]));
    }
    // A typical notification, as in the README.
    Ui simple = {.status = "Sent 1    Last one visible"};
    uiMove(&simple, UiRow_Type);
    uiChange(&simple, 1);
    save(&simple, argv[1]);

    Ui ui = {.status = "Library started"};

    // Every choice of every row gives a notification with a text, and can be drawn.
    for (uint32_t row = 0; row < UiRow_Count; row++) {
        uint32_t count = 0;
        do {
            uiChange(&ui, 1);
            CHECK(uiGetNotification(&ui).text[0] != '\0');
            count++;
        } while (ui.choices[ui.row] != 0 && count < 10);
        CHECK(count > 1 && count < 10);
        uiMove(&ui, 1);
    }
    CHECK(ui.row == UiRow_Position);

    // The code is the longest when nothing has its default value.
    for (uint32_t row = 0; row < UiRow_Count; row++) {
        uiChange(&ui, 1);
        uiMove(&ui, 1);
    }
    ui.row = UiRow_Icon;
    uiChange(&ui, 1);
    CHECK(uiTouch(&ui, 400, 400) == UiAction_None && ui.row == UiRow_Duration);
    CHECK(uiTouch(&ui, 100, 600) == UiAction_Send && uiTouch(&ui, 1200, 600) == UiAction_Quit);
    CHECK(uiTouch(&ui, 620, 235) == UiAction_None && ui.row == UiRow_Icon);
    (void)snprintf(ui.status, sizeof(ui.status), "Sent 3   Last touch: 620, 235");
    ui.choices[UiRow_Icon] = 2;
    ui.choices[UiRow_Duration] = 3;
    ui.choices[UiRow_Title] = 0;
    save(&ui, argv[2]);
    puts("showcase ok");
    return 0;
}
