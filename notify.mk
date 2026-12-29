# Include this file from a homebrew Makefile. Add SW2NOTIFY_CFLAGS to the compiler
# flags, and SW2NOTIFY_LIB to the prerequisites and link inputs. See docs/DEVELOPER_GUIDE.md.
SW2NOTIFY_DIR := $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
SW2NOTIFY_CFLAGS := -I$(SW2NOTIFY_DIR)/include
SW2NOTIFY_HEADERS := $(SW2NOTIFY_DIR)/include/notify.h
SW2NOTIFY_LIB := $(SW2NOTIFY_DIR)/build/libnotify.a

# Ask the library's Makefile on every build whether the archive is stale. An
# unchanged archive keeps its timestamp, so it does not relink the homebrew.
.PHONY: notify-force
$(SW2NOTIFY_LIB): notify-force
	@$(MAKE) --no-print-directory -s -C $(SW2NOTIFY_DIR) build/libnotify.a
