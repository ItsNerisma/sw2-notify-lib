# Copy this folder, then change NAME, TITLE, AUTHOR and SW2NOTIFY.
NAME := my-homebrew
TITLE := My homebrew
AUTHOR := Me
SW2NOTIFY ?= ../..

export DEVKITPRO ?= /opt/devkitpro
SDK := $(DEVKITPRO)/libounce
CC := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc

.DEFAULT_GOAL := all
include $(SDK)/switch2_cpu.mk
include $(SW2NOTIFY)/notify.mk

CFLAGS := $(SWITCH2_CPU) -mtp=soft -fPIE -O2 -Wall -Wextra -ffunction-sections -fdata-sections \
          -D__SWITCH__ -D__SWITCH2__ -I$(SDK)/include $(SW2NOTIFY_CFLAGS)
LDFLAGS := -specs=$(SDK)/switch.specs -Wl,--nx-module-name=$(NAME) -L$(SDK)/lib
LIBS := $(SW2NOTIFY_LIB) -lounce -lm

.PHONY: all clean
all: build/$(NAME).nro

build/$(NAME).nro: build/$(NAME).elf icon.jpg
	$(DEVKITPRO)/tools/bin/nacptool --create "$(TITLE)" "$(AUTHOR)" 1.0.0 build/$(NAME).nacp
	$(DEVKITPRO)/tools/bin/elf2nro $< $@ --icon=icon.jpg --nacp=build/$(NAME).nacp

build/$(NAME).elf: main.c $(SW2NOTIFY_LIB) $(SW2NOTIFY_HEADERS) Makefile
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) main.c $(LIBS) -o $@

clean:
	rm -rf build
