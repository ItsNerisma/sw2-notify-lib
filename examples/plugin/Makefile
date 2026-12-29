# Copy this folder, then change NAME and SW2NOTIFY.
NAME := my-plugin
SW2NOTIFY ?= ../..

export DEVKITPRO ?= /opt/devkitpro
SDK := $(DEVKITPRO)/libounce
PORTLIB := $(DEVKITPRO)/portlibs/switch2
CC := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
# HEN needs the folder and the file to have the same name.
PLUGIN := build/kaihen/plugins/$(NAME)/$(NAME).nso

.DEFAULT_GOAL := all
include $(SDK)/switch2_cpu.mk
include $(SW2NOTIFY)/notify.mk

CFLAGS := $(SWITCH2_CPU) -mtp=soft -fPIE -Os -Wall -Wextra -ffunction-sections -fdata-sections \
          -D__SWITCH__ -D__SWITCH2__ -I$(SDK)/include -I$(PORTLIB)/include \
          $(SW2NOTIFY_CFLAGS)
LDFLAGS := -specs=$(SDK)/switch.specs -Wl,--nx-module-name=$(NAME) -L$(PORTLIB)/lib -L$(SDK)/lib
LIBS := $(SW2NOTIFY_LIB) -lkaihen_plugin -lounce_core -lm

.PHONY: all clean
all: $(PLUGIN)

$(PLUGIN): build/$(NAME).elf
	mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/elf2nso $< $@

build/$(NAME).elf: main.c $(SW2NOTIFY_LIB) $(SW2NOTIFY_HEADERS) Makefile
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) main.c $(LIBS) -o $@

clean:
	rm -rf build
