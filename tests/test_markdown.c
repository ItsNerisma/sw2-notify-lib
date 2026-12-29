#include <stdint.h>
#include <string.h>

#include "check.h"
#include "markdown.h"

/* In the expected texts, B and I stand for the marks of card.h. */
static void check(const char* text, const char* expected) {
    char converted[256];
    (void)snprintf(converted, sizeof(converted), "%s", text);
    markdownConvert(converted);
    for (char* character = converted; *character != '\0'; character++) {
        if (*character == '\x01') {
            *character = 'B';
        } else if (*character == '\x02') {
            *character = 'I';
        }
    }
    if (strcmp(converted, expected) != 0) {
        fprintf(stderr, "\"%s\" gives \"%s\", not \"%s\"\n", text, converted, expected);
        exit(1);
    }
}

/* Every text of up to 8 of these characters: a style always ends, and nothing is lost. */
static void checkAllShortTexts(void) {
    static const char characters[] = "* \\a";
    for (uint32_t length = 0; length <= 8; length++) {
        for (uint32_t code = 0; code < 1u << (2 * length); code++) {
            char text[9] = {0};
            for (uint32_t i = 0; i < length; i++) {
                text[i] = characters[code >> (2 * i) & 3];
            }
            // Its exact size, so that the sanitizer sees any access outside.
            char* converted = malloc(length + 1);
            CHECK(converted != NULL);
            memcpy(converted, text, length + 1);
            markdownConvert(converted);
            uint32_t bold_marks = 0, italic_marks = 0, letters = 0;
            for (const char* character = converted; *character != '\0'; character++) {
                bold_marks += *character == '\x01';
                italic_marks += *character == '\x02';
                letters += *character == 'a';
            }
            for (uint32_t i = 0; i < length; i++) {
                letters -= text[i] == 'a';
            }
            if (bold_marks % 2 != 0 || italic_marks % 2 != 0 || letters != 0) {
                fprintf(stderr, "wrong marks for \"%s\"\n", text);
                exit(1);
            }
            free(converted);
        }
    }
}

int main(void) {
    check("", "");
    check("plain", "plain");
    check("**plugin-echo** started", "Bplugin-echoB started");
    check("*a* **b** ***c***", "IaI BbB BIcBI");
    check("**a *b* c**", "Ba IbI cB");
    check("**a *b***", "Ba IbBI");
    check("**two\nlines**", "Btwo\nlinesB");
    check("*.nso and *.nro", "*.nso and *.nro");
    check("* one\n* two", "* one\n* two");
    check("2 * 3 * 4", "2 * 3 * 4");
    check("**not closed", "**not closed");
    check("**a*", "**a*");
    check("*a***", "IaI**");
    check("****a****", "****a****");
    check("my_plugin_name", "my_plugin_name");
    check("\\*a\\* \\n", "*a* \\n");
    check("**\\***", "B*B");
    checkAllShortTexts();
    puts("markdown ok");
    return 0;
}
