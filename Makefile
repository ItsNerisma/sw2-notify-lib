DEVKITPRO ?= /opt/devkitpro
export DEVKITPRO
SDK := $(DEVKITPRO)/libounce
TOOLS := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
CC := $(TOOLS)gcc
ELF2NSO := $(DEVKITPRO)/tools/bin/elf2nso
HOST_CC ?= cc
.DEFAULT_GOAL := all
include $(SDK)/switch2_cpu.mk

PORTLIB := $(DEVKITPRO)/portlibs/switch2
# C code never unwinds its stack, and these tables would stay in memory.
UNWIND := -fno-unwind-tables -fno-asynchronous-unwind-tables
# The asserts of stb would bring in the whole of stdio.
NO_ASSERT := -DNDEBUG
WARNINGS := -Wall -Wextra -Werror
# Small code, except for what draws each frame of an animation.
OPTIMIZE := -Os
build/image.o: OPTIMIZE := -O2
CFLAGS = $(SWITCH2_CPU) $(UNWIND) -mtp=soft -fPIE $(OPTIMIZE) $(WARNINGS) \
          -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ $(NO_ASSERT) \
          -I$(SDK)/include -I$(PORTLIB)/include -isystem third_party -Iinclude

LIB := build/libnotify.a
LIB_SOURCES := $(wildcard src/*.c)
LIB_OBJECTS := $(LIB_SOURCES:src/%.c=build/%.o)
HEADERS := $(wildcard src/*.h) include/notify.h $(wildcard third_party/*.h)

# The same plugin under two names, to test on the console a stack with two homebrew. HEN
# needs the folder and the NSO to share the name, and the logger uses it too. libkaihen
# must provide pluginServiceAcceptExit, which 20261201.1 lacks.
PLUGIN_LIB := $(PORTLIB)/lib/libkaihen_plugin.a
DEMOS := sw2-notify-demo sw2-notify-demo2
DEMO_NSOS := $(foreach demo,$(DEMOS),build/kaihen/plugins/$(demo)/$(demo).nso)
build/sw2-notify-demo.elf: DEMO_FLAGS := -DDEMO_TITLE='"Démo 1"' -DDEMO_COLOR=0x3DA5F4
build/sw2-notify-demo2.elf: DEMO_FLAGS := -DDEMO_TITLE='"Démo 2"' -DDEMO_COLOR=0xF4A53D

SHOWCASE := build/sw2-notify-showcase.nro
SHOWCASE_SOURCES := $(wildcard examples/showcase/*.c)
# make LOG=1 makes the showcase write /sw2-notify-showcase.log on the SD card.
ifdef LOG
SHOWCASE_SOURCES += tests/sd_log.c
SHOWCASE_FLAGS := -DSD_LOG_NAME='"sw2-notify-showcase"'
endif
ICON := examples/nro/icon.jpg

# These have their own Makefile, for homebrew authors to copy.
EXAMPLES := examples/plugin examples/nro

.PHONY: all check test preview clean $(EXAMPLES)
.DELETE_ON_ERROR:
.SECONDARY:

all: $(LIB) $(DEMO_NSOS) $(SHOWCASE) $(EXAMPLES)

$(EXAMPLES): $(LIB)
	$(MAKE) -C $@

build/%.o: src/%.c $(HEADERS) Makefile
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

# One object that exports only the notify* functions of notify.h, so that the
# library's other names cannot clash with those of a homebrew.
build/notify-combined.o: $(LIB_OBJECTS)
	$(CC) -nostdlib -r $^ -o $@
	$(TOOLS)objcopy --wildcard --keep-global-symbol='notify*' $@

$(LIB): build/notify-combined.o
	rm -f $@
	$(TOOLS)gcc-ar rcs $@ $^

build/%.elf: tests/stack_plugin.c tests/sd_log.c tests/sd_log.h $(LIB) $(HEADERS) $(PLUGIN_LIB) \
             Makefile
	$(CC) $(CFLAGS) $(DEMO_FLAGS) -DSD_LOG_NAME='"$*"' -specs=$(SDK)/switch.specs \
	    -Wl,--nx-module-name=$* \
	    tests/stack_plugin.c tests/sd_log.c $(LIB) $(PLUGIN_LIB) -L$(SDK)/lib -lounce_core -lm -o $@

build/sw2-notify-showcase.elf: OPTIMIZE := -O2
build/sw2-notify-showcase.elf: $(SHOWCASE_SOURCES) $(wildcard examples/showcase/*.h) $(LIB) \
                               $(HEADERS) Makefile
	$(CC) $(CFLAGS) $(SHOWCASE_FLAGS) -specs=$(SDK)/switch.specs \
	    -Wl,--nx-module-name=sw2-notify-showcase \
	    $(SHOWCASE_SOURCES) $(LIB) -L$(SDK)/lib -lounce -lm -o $@

$(SHOWCASE): build/sw2-notify-showcase.elf $(ICON)
	$(DEVKITPRO)/tools/bin/nacptool --create "Notifications demo" sw2-notify-lib 1.0.0 \
	    build/sw2-notify-showcase.nacp
	$(DEVKITPRO)/tools/bin/elf2nro $< $@ --icon=$(ICON) --nacp=build/sw2-notify-showcase.nacp

define DEMO_RULE
build/kaihen/plugins/$(1)/$(1).nso: build/$(1).elf
	mkdir -p $$(@D)
	$(ELF2NSO) $$< $$@
endef
$(foreach demo,$(DEMOS),$(eval $(call DEMO_RULE,$(demo))))

check:
	$(CC) $(CFLAGS) -fsyntax-only $(LIB_SOURCES)
	$(CC) $(CFLAGS) -DDEMO_TITLE='""' -DDEMO_COLOR=0 -fsyntax-only tests/stack_plugin.c
	$(CC) $(CFLAGS) -fsyntax-only $(SHOWCASE_SOURCES) $(EXAMPLES:%=%/main.c)

# PC checks, which need no console.
PREVIEW_FONTS ?= /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf \
                 /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc
HOST_CFLAGS := -std=c11 -g -O1 $(WARNINGS) -fsanitize=address,undefined \
               -Iinclude -Isrc -isystem third_party
RUN_HOST := ASAN_OPTIONS=detect_leaks=0

build/host/test_%: tests/test_%.c src/%.c src/%.h tests/check.h Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) tests/test_$*.c src/$*.c -o $@

# The library itself, five times, against the fake console of test_library.c.
FAKE_CFLAGS := -std=gnu11 -g -O1 $(WARNINGS) -Itests/fake -Iinclude -Isrc \
               -isystem third_party
INSTANCE_SOURCES := tests/library_instance.c src/leader.c src/outbox.c src/screen.c \
                    src/stack.c src/card.c src/image.c src/markdown.c
LIBRARY_COPIES := $(foreach copy,1 2 3 4 5,build/host/instance$(copy).so)

build/host/instance%.so: $(INSTANCE_SOURCES) tests/fake/switch.h $(HEADERS) Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(FAKE_CFLAGS) -fPIC -shared -Wl,-Bsymbolic $(INSTANCE_SOURCES) -lm -o $@

build/host/test_library: tests/test_library.c src/image.c tests/fake/switch.h tests/check.h \
                         $(HEADERS) Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(FAKE_CFLAGS) -rdynamic tests/test_library.c src/image.c -ldl -o $@

build/host/test_nro_icon: tests/test_nro_icon.c src/nro_icon.c src/card.c tests/fake/switch.h \
                          tests/check.h $(HEADERS) Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -std=gnu11 -Itests/fake tests/test_nro_icon.c src/nro_icon.c \
	    src/card.c -lm -o $@

build/host/test_ultrahand: tests/test_ultrahand.c src/ultrahand.c tests/fake/switch.h tests/check.h \
                           $(HEADERS) Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -std=gnu11 -Itests/fake tests/test_ultrahand.c src/ultrahand.c -o $@

test: build/host/test_stack build/host/test_image build/host/test_markdown build/host/test_nro_icon \
      build/host/test_ultrahand build/host/test_library $(LIBRARY_COPIES)
	$(RUN_HOST) build/host/test_stack
	$(RUN_HOST) build/host/test_image
	$(RUN_HOST) build/host/test_markdown
	$(RUN_HOST) build/host/test_nro_icon $(ICON) build/host
	$(RUN_HOST) build/host/test_ultrahand build/host/longest.json
	build/host/test_library $(LIBRARY_COPIES) $(firstword $(PREVIEW_FONTS)) build

build/host/card_preview: tests/card_preview.c src/card.c src/markdown.c $(HEADERS) Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) tests/card_preview.c src/card.c src/markdown.c -lm -o $@

build/host/showcase_preview: tests/showcase_preview.c examples/showcase/ui.c \
                             examples/showcase/ui.h tests/check.h $(HEADERS) Makefile
	mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -Iexamples/showcase tests/showcase_preview.c \
	    examples/showcase/ui.c -lm -o $@

preview: build/host/card_preview build/host/showcase_preview
	$(RUN_HOST) build/host/card_preview build/preview.ppm $(PREVIEW_FONTS)
	$(RUN_HOST) build/host/showcase_preview build/showcase-simple.ppm build/showcase-custom.ppm \
	    $(PREVIEW_FONTS)

clean:
	rm -rf build $(EXAMPLES:%=%/build)
