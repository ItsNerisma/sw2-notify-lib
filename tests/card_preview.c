/* Draws sample cards over a test background and writes them as a PPM image:
 *     card_preview <output.ppm> <font> [fallback font...] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "card.h"
#include "markdown.h"

#define COLUMN_PX 448u
#define WIDTH_PX (3 * COLUMN_PX + 16u)
#define HEIGHT_PX 720u
#define ICON_PX 64u
#define MARGIN_PX 16u
#define GAP_PX 8u

static uint8_t g_image[WIDTH_PX * HEIGHT_PX * 3];
static uint8_t g_icon[ICON_PX * ICON_PX * 4];
static uint8_t g_scaled_icon[CARD_ICON_BYTES];

static void blendPixel(void* context, uint32_t x_px, uint32_t y_px, uint32_t rgba) {
    (void)context;
    if (x_px >= WIDTH_PX || y_px >= HEIGHT_PX) {
        return;
    }
    uint8_t* pixel = g_image + (y_px * WIDTH_PX + x_px) * 3;
    for (uint32_t i = 0; i < 3; i++) {
        pixel[i] = (uint8_t)((rgba >> (8 * i) & 0xFF) + pixel[i] * (255 - (rgba >> 24)) / 255);
    }
}

static void fillSamples(void) {
    for (uint32_t y = 0; y < HEIGHT_PX; y++) {
        for (uint32_t x = 0; x < WIDTH_PX; x++) {
            uint8_t* pixel = g_image + (y * WIDTH_PX + x) * 3;
            pixel[0] = (uint8_t)(60 + x * 120 / WIDTH_PX);
            pixel[1] = (uint8_t)(150 - y * 60 / HEIGHT_PX);
            pixel[2] = (x / 40 + y / 40) % 2 != 0 ? 200 : 170;
        }
    }
    for (uint32_t y = 0; y < ICON_PX; y++) {
        for (uint32_t x = 0; x < ICON_PX; x++) {
            const int dx = (int)x * 2 + 1 - (int)ICON_PX;
            const int dy = (int)y * 2 + 1 - (int)ICON_PX;
            const uint8_t color[4] = {0x3D, 0xA5, 0xF4,
                                      dx * dx + dy * dy < (int)(ICON_PX * ICON_PX) ? 0xFF : 0};
            memcpy(g_icon + (y * ICON_PX + x) * 4, color, sizeof(color));
        }
    }
}

static uint8_t* readFile(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }
    (void)fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    rewind(file);
    uint8_t* data = size > 0 ? malloc((size_t)size) : NULL;
    if (data != NULL && fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        data = NULL;
    }
    (void)fclose(file);
    return data;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <output.ppm> <font> [fallback font...]\n", argv[0]);
        return 2;
    }
    for (int i = 2; i < argc; i++) {
        const uint8_t* data = readFile(argv[i]);  // Used until exit.
        if (data == NULL || !cardAddFont(data)) {
            fprintf(stderr, "cannot use font %s\n", argv[i]);
            return 1;
        }
    }
    fillSamples();
    cardScaleIcon(g_icon, ICON_PX, g_scaled_icon);

    static const struct {
        Notification notification;
        bool has_icon;
        uint32_t column;
    } samples[] = {
        {{.title = "sw2-webfile-manager", .text = "Fichier reçu"}, true, 0},
        {{.title = "Démo 1", .text = "Notification 1 sur 4"}, true, 0},
        {{.text = "Sauvegarde terminée"}, false, 0},
        {{.text = "OK"}, false, 0},
        {{.title = "khtools", .text = "**plugin-echo** started", .markdown = true}, true, 0},
        {{.title = "Styles",
          .text = "Normal, **gras**, *italique*, ***les deux***, puis **un passage en gras assez "
                  "long pour *changer de ligne* en route** et *.nso",
          .markdown = true},
         true, 2},
        {{.title = "Envoi", .text = "photos.zip : 45 %", .progress = 45, .progress_total = 100},
         true, 0},
        {{.title = "Envoi",
          .text = "Démarrage",
          .max_width_px = 260,
          .progress = 0,
          .progress_total = 5000000000},
         false, 0},
        {{.text = "Manette connectée"}, true, 0},
        {{.title = "Un titre beaucoup trop long pour tenir sur une seule ligne de la carte",
          .text = "Un contenu assez long pour occuper plusieurs lignes, avec des mots de tailles "
                  "différentes, puis encore du texte qui dépasse la quatrième ligne et doit finir "
                  "par des points de suspension au lieu de sortir de la carte.",
          .progress = 7,
          .progress_total = 7},
         true, 1},
        {{.title = "Lignes", .text = "Première\nDeuxième\n\nQuatrième"}, false, 1},
        {{.title = "日本語",
          .text = "ダウンロードが完了しました。とても長い文章でも正しく折り返されます。"},
         true, 1},
        {{.text = "Unmotsansaucunespacequiestvraimentbeaucouptroplongpourlacarte"}, false, 1},
        {{.text = "Octets \xFF\xC3 invalides \xE2\x82"}, false, 1},
        {{.title = "Webfile Manager", .text = "Fichier reçu", .type = NotifyType_Success},
         false, 2},
        {{.title = "Webfile Manager", .text = "Envoi interrompu", .type = NotifyType_Error},
         false, 2},
        {{.title = "Batterie", .text = "Il reste 10 %", .type = NotifyType_Warning}, false, 2},
        {{.text = "Mise à jour disponible", .type = NotifyType_Info}, false, 2},
        {{.title = "Thème clair",
          .text = "Deux couleurs suffisent",
          .progress = 1,
          .progress_total = 3,
          .colors = {.background = NOTIFY_RGB(245, 245, 250), .text = NOTIFY_RGB(30, 30, 40)}},
         true, 2},
        {{.title = "Couleurs",
          .text = "Toutes choisies",
          .type = NotifyType_Success,
          .colors = {.background = NOTIFY_RGB(0, 0, 0),
                     .text = NOTIFY_RGB(255, 220, 120),
                     .title = NOTIFY_RGB(255, 120, 200),
                     .border = NOTIFY_RGB(255, 120, 200),
                     .accent = NOTIFY_RGB(150, 60, 220)}},
         false, 2},
    };
    uint32_t top_px[3] = {MARGIN_PX, MARGIN_PX, MARGIN_PX};
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        Notification notification = samples[i].notification;
        notification.icon_rgba = samples[i].has_icon ? g_scaled_icon : NULL;
        const uint32_t column = samples[i].column;
        char text[1024];
        (void)snprintf(text, sizeof(text), "%s", notification.text);
        if (notification.markdown) {
            markdownConvert(text);
            notification.text = text;
        }
        CardLayout layout;
        if (!cardLayOut(&notification, &layout)) {
            fprintf(stderr, "sample %zu was not laid out\n", i);
            return 1;
        }
        const uint32_t right_px = WIDTH_PX - column * COLUMN_PX - MARGIN_PX;
        cardDraw(&layout, right_px - layout.width_px, top_px[column], blendPixel, NULL);
        top_px[column] += layout.height_px + GAP_PX;
    }
    const Notification empty = {.title = "Title", .text = ""};
    CardLayout layout;
    if (cardLayOut(&empty, &layout)) {
        fprintf(stderr, "a card without text was laid out\n");
        return 1;
    }

    FILE* output = fopen(argv[1], "wb");
    if (output == NULL) {
        return 1;
    }
    fprintf(output, "P6 %u %u 255\n", WIDTH_PX, HEIGHT_PX);
    const bool written = fwrite(g_image, sizeof(g_image), 1, output) == 1;
    return fclose(output) == 0 && written ? 0 : 1;
}
