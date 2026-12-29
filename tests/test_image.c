#include <string.h>

#include "check.h"
#include "image.h"

static uint8_t g_image[IMAGE_SIZE_BYTES];
static uint32_t g_expected[IMAGE_HEIGHT_PX][IMAGE_WIDTH_PX];
static uint32_t g_expected_image[IMAGE_SIZE_BYTES / 4];

/* Compares the image with g_expected written pixel by pixel. */
static void checkImage(void) {
    for (uint32_t y = 0; y < IMAGE_HEIGHT_PX; y++) {
        const ImageSource row = {g_expected[y], IMAGE_WIDTH_PX, IMAGE_WIDTH_PX, 1};
        imageWrite((uint8_t*)g_expected_image, (ImageArea){0, y, IMAGE_WIDTH_PX, 1}, &row, 0,
                   (int32_t)y, IMAGE_OPAQUE);
    }
    CHECK(memcmp(g_image, g_expected_image, sizeof(g_image)) == 0);
}

int main(void) {
    // Every pixel has its own place: distinct values survive a full write.
    uint32_t value = 1;
    for (uint32_t y = 0; y < IMAGE_HEIGHT_PX; y++) {
        for (uint32_t x = 0; x < IMAGE_WIDTH_PX; x++) {
            g_expected[y][x] = value++;
        }
    }
    const ImageSource whole = {&g_expected[0][0], IMAGE_WIDTH_PX, IMAGE_WIDTH_PX, IMAGE_HEIGHT_PX};
    imageWrite(g_image, (ImageArea){0, 0, IMAGE_WIDTH_PX, IMAGE_HEIGHT_PX}, &whole, 0, 0,
               IMAGE_OPAQUE);
    static bool seen[IMAGE_WIDTH_PX * IMAGE_HEIGHT_PX + 1];
    for (size_t i = 0; i < sizeof(g_image) / 4; i++) {
        uint32_t pixel;
        memcpy(&pixel, g_image + i * 4, 4);
        CHECK(pixel >= 1 && pixel < value && !seen[pixel]);
        seen[pixel] = true;
    }

    // Up and down, both shorter and longer than the distance.
    static const int32_t moves[][5] = {{832, 104, 432, 300, -88}, {832, 200, 432, 50, -90},
                                       {16, 300, 80, 300, 88},    {424, 400, 432, 50, 90},
                                       {0, 720, 12, 0, -88},      {0, 0, 12, 0, 88}};
    for (size_t i = 0; i < sizeof(moves) / sizeof(moves[0]); i++) {
        const ImageArea area = {(uint32_t)moves[i][0], (uint32_t)moves[i][1],
                                (uint32_t)moves[i][2], (uint32_t)moves[i][3]};
        static uint32_t moved[IMAGE_HEIGHT_PX][IMAGE_WIDTH_PX];
        for (uint32_t y = 0; y < area.height_px; y++) {
            uint32_t* row = &g_expected[area.top_px + y][area.left_px];
            memcpy(moved[y], row, area.width_px * 4);
            memset(row, 0, area.width_px * 4);
        }
        for (uint32_t y = 0; y < area.height_px; y++) {
            memcpy(&g_expected[(int32_t)(area.top_px + y) + moves[i][4]][area.left_px], moved[y],
                   area.width_px * 4);
        }
        imageMove(g_image, area, moves[i][4]);
        checkImage();
    }

    // A card that crosses its area, by each side, with another card next to it in memory.
    enum { WIDTH = 432, HEIGHT = 20, STRIDE = 440, LEFT = 832, TOP = 300, AREA_WIDTH = 448 };
    static uint32_t card[HEIGHT][STRIDE];
    for (uint32_t y = 0; y < HEIGHT; y++) {
        for (uint32_t x = 0; x < STRIDE; x++) {
            card[y][x] = x < WIDTH ? 0xFF804020u + x % 16 : 0x12345678u;
        }
    }
    const ImageSource source = {&card[0][0], STRIDE, WIDTH, HEIGHT};
    static const int32_t shifts[][2] = {{448, 0}, {447, 0},  {100, 0}, {3, 0},   {-1, 0},
                                        {-9, 0},  {-431, 0}, {-2000, 0}, {0, -7}, {0, 7},
                                        {5, -30}, {0, 0}};
    for (size_t i = 0; i < sizeof(shifts) / sizeof(shifts[0]); i++) {
        for (int32_t y = 0; y < HEIGHT; y++) {
            for (int32_t x = 0; x < AREA_WIDTH; x++) {
                const int32_t from_x = x - shifts[i][0], from_y = y - shifts[i][1];
                const bool covered =
                    from_x >= 0 && from_x < WIDTH && from_y >= 0 && from_y < HEIGHT;
                g_expected[TOP + y][LEFT + x] = covered ? card[from_y][from_x] : 0;
            }
        }
        imageWrite(g_image, (ImageArea){LEFT, TOP, AREA_WIDTH, HEIGHT}, &source,
                   LEFT + shifts[i][0], TOP + shifts[i][1], IMAGE_OPAQUE);
        checkImage();
    }
    const ImageArea place = {LEFT, TOP, WIDTH, HEIGHT};
    imageFade(g_image, place, IMAGE_OPAQUE / 2);
    for (uint32_t y = 0; y < HEIGHT; y++) {
        for (uint32_t x = 0; x < WIDTH; x++) {
            g_expected[TOP + y][LEFT + x] = 0x7F402010u + x % 16 / 2;
        }
    }
    checkImage();
    imageFade(g_image, place, 0);
    for (uint32_t y = 0; y < HEIGHT; y++) {
        memset(&g_expected[TOP + y][LEFT], 0, WIDTH * 4);
    }
    checkImage();
    puts("image ok");
    return 0;
}
