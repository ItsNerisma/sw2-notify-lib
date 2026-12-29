/* Usage: test_nro_icon <icon.jpg> <work folder> */
#include <string.h>
#include <switch.h>

#include "check.h"
#include "nro_icon.h"

#define CODE_BYTES 0x1000u

static void writeNro(const char* path, const uint8_t* jpeg, size_t jpeg_size, size_t kept_size) {
    static uint8_t code[CODE_BYTES];
    const NroHeader header = {.magic = NROHEADER_MAGIC, .size = CODE_BYTES};
    memcpy(code + sizeof(NroStart), &header, sizeof(header));
    const NroAssetHeader assets = {.magic = NROASSETHEADER_MAGIC,
                                   .icon = {.offset = sizeof(assets), .size = jpeg_size}};
    FILE* file = fopen(path, "wb");
    CHECK(file != NULL && fwrite(code, sizeof(code), 1, file) == 1);
    CHECK(fwrite(&assets, sizeof(assets), 1, file) == 1);
    CHECK(fwrite(jpeg, 1, kept_size, file) == kept_size);
    fclose(file);
}

int main(int argc, char** argv) {
    CHECK(argc == 3);
    static uint8_t jpeg[0x40000];
    FILE* file = fopen(argv[1], "rb");
    CHECK(file != NULL);
    const size_t size = fread(jpeg, 1, sizeof(jpeg), file);
    fclose(file);
    char path[512];
    snprintf(path, sizeof(path), "%s/icon.nro", argv[2]);
    static uint8_t icon[CARD_ICON_BYTES];

    writeNro(path, jpeg, size, size);
    CHECK(nroIconLoad(path, icon));
    // The background of examples/nro/icon.jpg, near the left edge.
    const uint8_t* pixel = icon + (CARD_ICON_SIZE_PX / 2 * CARD_ICON_SIZE_PX + 1) * 4;
    CHECK(abs(pixel[0] - 0x7C) < 8 && abs(pixel[1] - 0x5C) < 8 && abs(pixel[2] - 0xF0) < 8);
    CHECK(pixel[3] == 0xFF);

    writeNro(path, jpeg, size, size / 2);
    CHECK(!nroIconLoad(path, icon));  // The file ends too early.
    writeNro(path, jpeg, 0, 0);
    CHECK(!nroIconLoad(path, icon));
    memset(jpeg, 0x55, size);
    writeNro(path, jpeg, size, size);
    CHECK(!nroIconLoad(path, icon));
    CHECK(!nroIconLoad(argv[1], icon));
    CHECK(!nroIconLoad("/nonexistent.nro", icon));
    puts("nro icon ok");
    return 0;
}
