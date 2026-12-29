<div align="center">

# sw2-notify-lib

**Show notifications from your Switch 2 homebrew**

[Install](#install) · [Demo](#demo) · [Options](#options) · [Functions](#functions) · [Good to know](#good-to-know) · [Developer guide](docs/DEVELOPER_GUIDE.md)

A C library for kaiHEN plugins and NROs. Cards appear over the HOME Menu or a game, nothing else needed :)

**Everything happens in RAM: the library draws its cards without writing any file to the SD card.**

</div>

![A notification in the top right corner of the HOME Menu](docs/home-menu.jpg)

> [!NOTE]
> If Ultrahand is running, it shows the notifications instead, in its own style. Your code stays the same, but only the title, text, type and duration are kept. See [Ultrahand](docs/DEVELOPER_GUIDE.md#ultrahand).

## Simple code

```c
#include "notify.h"

notifyInitialize();  // Once, at startup.

notifyShow(&(Notification){
    .title = "Backup",
    .text = "Every save was copied.",
});

notifyExit();  // Before your homebrew exits.
```

## Install

Requires devkitPro (devkitA64, libounce, `elf2nso`) and libkaihen from [kaiHEN](https://github.com/ouncebrew/kaihen)'s `main` branch.

```sh
git clone https://github.com/ItsNerisma/sw2-notify-lib.git
```

**New homebrew:** copy [examples/plugin](examples/plugin) or [examples/nro](examples/nro), set `NAME` and `SW2NOTIFY` in its `Makefile`, and run `make`.

**Existing homebrew:** add this to your `Makefile`, then add `$(SW2NOTIFY_LIB)` to the prerequisites of your ELF.

```make
.DEFAULT_GOAL := all
SW2NOTIFY ?= ../sw2-notify-lib
include $(SW2NOTIFY)/notify.mk

CFLAGS += $(SW2NOTIFY_CFLAGS)
LIBS := $(SW2NOTIFY_LIB) -lkaihen_plugin -lounce_core -lm
```

In an NRO, link `-lounce -lm` after the library instead.

In a plugin, call `notifyInitialize` after `pluginRuntimeInitialize`, and `notifyExit` before `pluginServiceStop` and `pluginRuntimeExit`.

## Demo

Try every option on your own console: pick a position, a type or colors, press A, and the card appears. The code to write is on the right.

![The demo: options on the left, the matching code on the right](docs/demo.jpg)

Download `sw2-notify-showcase.nro` from the [latest release](https://github.com/ItsNerisma/sw2-notify-lib/releases/latest) and copy it to `/switch/` on the SD card, then open **Notifications demo**.

To build it yourself, run `make -C sw2-notify-lib` and copy `sw2-notify-lib/build/sw2-notify-showcase.nro` to `/switch/` instead.

## Options

Only `text` is required.

| Field | Value | Default |
| --- | --- | --- |
| `text` | UTF-8, up to four lines | |
| `title` | One line | None |
| `type` | `NotifyType_Success`, `_Error`, `_Warning`, `_Info` | `_Plain` |
| `position` | `NotifyPosition_TopLeft`, `_TopCenter`, `_TopRight`, `_BottomLeft`, `_BottomCenter`, `_BottomRight` | `_TopRight` |
| `duration_ms` | 1000 to 10000 | 3000 |
| `icon_rgba`, `icon_size_px` | Square RGBA8 image, up to 1024 px | None |
| `progress`, `progress_total` | Progress bar | None |
| `colors` | `background`, `text`, `title`, `border`, `accent`, made with `NOTIFY_RGB(r, g, b)` | Dark blue |
| `max_width_px` | 160 to 432 | 432 |
| `markdown` | `true` shows `**bold**`, `*italic*` and `***both***` in `text` | `false` |
| `ignore_touch` | `true` keeps the card when it is touched | `false` |

## Functions

| Function | Effect |
| --- | --- |
| [notifyShow](docs/DEVELOPER_GUIDE.md#notifyshow) | Returns a `NotifyId`, or 0 if refused |
| [notifyUpdate](docs/DEVELOPER_GUIDE.md#notifyupdate) | Replaces the content, for example to move a progress bar. Returns false if the card is gone |
| [notifyGetState](docs/DEVELOPER_GUIDE.md#notifygetstate) | Waiting, visible or ended |
| [notifyClose](docs/DEVELOPER_GUIDE.md#notifyclose) | Closes the card |
| [notifySetDefaults](docs/DEVELOPER_GUIDE.md#notifysetdefaults) | Sets what the next ones leave out: title, icon, duration, position, width, colors |
| [notifyUseNroIcon](docs/DEVELOPER_GUIDE.md#notifyusenroicon) | Uses the icon of the NRO by default |
| [notifyHandleCommand](docs/DEVELOPER_GUIDE.md#notifyhandlecommand) | Lets your plugin draw the cards of other homebrew |
| [notifySetLogger](docs/DEVELOPER_GUIDE.md#notifysetlogger) | Receives the library's messages |

Each link leads to a short example.

## Good to know

- **Several homebrew:** only one program can draw over the screen, so the oldest plugin that calls `notifyHandleCommand` draws the cards of all. See [Several homebrew](docs/DEVELOPER_GUIDE.md#several-homebrew).
- **Limits:** six notifications at a time for each homebrew. `notifyShow` returns 0 beyond that.
- **SD card:** notifications stay in RAM, even when they go from one homebrew to another. The only exception is Ultrahand, which receives them as small files on the SD card, so the library writes them only while Ultrahand is running.
- **Size:** about 64 KB in the NSO of a minimal plugin.
- **Memory:** about 91 KB, 20 KiB of heap, and 10 to 20 KiB for each notification. While cards are visible, 8 MiB more are borrowed from the console, or 12 MiB in an NRO.
- **Compatibility:** tested on firmware 23.0.1 only. In an NRO, animations can run below 60 frames per second.

## Documentation

| Document | What it covers |
| --- | --- |
| [Developer guide](docs/DEVELOPER_GUIDE.md) | Setup, customization, each function, behavior, troubleshooting, and how to work on the library |
| [notify.h](include/notify.h) | The exact contract of each function |
| [Third-party licenses](THIRD_PARTY_LICENSES.md) | The licenses of stb, libounce and libkaihen |

## License

[MIT](LICENSE). Uses [stb](https://github.com/nothings/stb), [libounce](https://github.com/ouncebrew/libounce) and libkaihen, under [their own licenses](THIRD_PARTY_LICENSES.md).
