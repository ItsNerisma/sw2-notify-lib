# Developer guide

How to use sw2-notify-lib in a kaiHEN plugin or an NRO. The exact contract of each function is in [include/notify.h](../include/notify.h).

| You want to | Go to |
| --- | --- |
| Add the library to your homebrew | [Setup](#setup) |
| Change what a card looks like | [Customize a card](#customize-a-card) |
| Look up a function | [Functions](#functions) |
| Show the progress of a transfer | [Recipe: progress of a transfer](#recipe-progress-of-a-transfer) |
| Know what happens with other homebrew or Ultrahand | [Behavior](#behavior) |
| Find out why nothing appears | [Troubleshooting](#troubleshooting) |
| Change the library itself | [Work on the library](#work-on-the-library) |

---

### Setup

#### New homebrew

1. Copy [examples/plugin](../examples/plugin) or [examples/nro](../examples/nro).
2. Set `NAME` and `SW2NOTIFY`, the path to the library, at the top of the `Makefile`.
3. Run `make`.

#### Existing homebrew

Include the library in your `Makefile`:

```make
.DEFAULT_GOAL := all
SW2NOTIFY ?= ../sw2-notify-lib
include $(SW2NOTIFY)/notify.mk

CFLAGS += $(SW2NOTIFY_CFLAGS)
```

Add `$(SW2NOTIFY_LIB)` to the prerequisites of your ELF, then link in this order:

| Homebrew | Link |
| --- | --- |
| Plugin | `$(SW2NOTIFY_LIB) -lkaihen_plugin -lounce_core -lm` |
| NRO | `$(SW2NOTIFY_LIB) -lounce -lm` |

#### Order of calls in a plugin

1. `pluginRuntimeInitializeWithService`, or `pluginRuntimeInitialize`
2. `notifyInitialize`
3. The work of your plugin
4. `notifyExit`
5. `pluginServiceStop`
6. `pluginRuntimeExit`

If your plugin sets `__nx_heap_size` to 0, its heap already holds all the memory: keep 8 MiB of it free for the cards.

#### Order of calls in an NRO

Call `notifyInitialize` when the NRO starts, and `notifyExit` before it exits. The NRO must be started by kaiHEN's loader.

---

### Customize a card

Only `text` is required. Fields left at zero get their default value.

#### Text and title

```c
notifyShow(&(Notification){.title = "Backup", .text = "First line\nSecond line"});
```

Both are in UTF-8. The title has one line, the text up to four. Long lines wrap at `max_width_px`, from 160 to 432 (default). The card shrinks to its content.

#### Bold and italic

```c
notifyShow(&(Notification){.text = "**photos.zip** was *copied*.", .markdown = true});
```

- `**bold**`, `*italic*` and `***both***` work in the text, and can continue on the next line. The title is always bold.
- Other Markdown stays as it is, including `_underscores_`: they are common in file names.
- Stars that do not surround words stay too, as in `*.nso and *.nro`. In a name that you do not control, write `\*` for each star.

#### Type

```c
notifyShow(&(Notification){.text = "The SD card is full.", .type = NotifyType_Error});
```

![Cards with each symbol, bold and italic words, a progress bar, and light colors](cards.png)

| Type | Symbol | Color |
| --- | --- | --- |
| `NotifyType_Plain` (default) | None | |
| `NotifyType_Success` | Check mark | Green |
| `NotifyType_Error` | Cross | Red |
| `NotifyType_Warning` | Exclamation mark | Orange |
| `NotifyType_Info` | Letter i | Blue |

#### Position

```c
notifyShow(&(Notification){.text = "Hello", .position = NotifyPosition_BottomCenter});
```

| | Left | Center | Right |
| --- | --- | --- | --- |
| Top | `NotifyPosition_TopLeft` | `NotifyPosition_TopCenter` | `NotifyPosition_TopRight` (default) |
| Bottom | `NotifyPosition_BottomLeft` | `NotifyPosition_BottomCenter` | `NotifyPosition_BottomRight` |

Cards of the same position pile up. Centered ones are at most 368 pixels wide.

#### Duration

```c
notifyShow(&(Notification){.text = "Read me", .duration_ms = 8000});
```

From 1000 to 10000 ms, 3000 by default. No card can stay forever, so none is left behind if your homebrew crashes.

#### Colors

```c
notifyShow(&(Notification){
    .text = "A light card.",
    .colors = {.background = NOTIFY_RGB(245, 245, 250), .text = NOTIFY_RGB(30, 30, 40)},
});
```

These two are enough: `title`, `border` and `accent` follow them unless you set them too. The accent colors the progress bar and the disc behind a symbol.

#### Icon

```c
notifyShow(&(Notification){.text = "Done", .icon_rgba = pixels, .icon_size_px = 64});
```

`pixels` is a square RGBA8 image of up to 1024x1024. It is scaled to 40 pixels and cropped to a disc, so keep the corners empty. PNG and JPEG files must be decoded first. An icon replaces the symbol of a type.

#### Progress bar

```c
notifyShow(&(Notification){.text = "photos.zip", .progress = 45, .progress_total = 100});
```

Any unit works, such as bytes. The bar is hidden while `progress_total` is 0. To make it move, see [the recipe](#recipe-progress-of-a-transfer).

---

### Functions

| Start and stop | Notifications | Settings |
| --- | --- | --- |
| [notifyInitialize](#notifyinitialize) | [notifyShow](#notifyshow) | [notifySetDefaults](#notifysetdefaults) |
| [notifyExit](#notifyexit) | [notifyUpdate](#notifyupdate) | [notifyUseNroIcon](#notifyusenroicon) |
| | [notifyGetState](#notifygetstate) | [notifyHandleCommand](#notifyhandlecommand) |
| | [notifyClose](#notifyclose) | [notifySetLogger](#notifysetlogger) |

#### notifyInitialize

Starts the library's thread. Returns false if it cannot.

```c
if (!notifyInitialize()) {
    // Your homebrew still works, without notifications.
}
```

In an NRO, the library then spends about half a second in the background looking for a plugin that draws. Call it early to keep the first card fast.

#### notifyExit

Stops the thread and drops the waiting notifications.

```c
notifyExit();
```

Never call it from the service handler of a plugin: the thread may be waiting for that handler.

#### notifyShow

Sends a notification and returns at once, with an id or 0.

```c
const NotifyId id = notifyShow(&(Notification){.text = "Hello"});
```

- The texts and the icon are copied: you can free yours right after.
- Any thread can call it.
- It returns 0 if the text is missing, if your homebrew already has six notifications, if memory is short, or if the library is not running.
- In C++, declare the `Notification` in a variable first.

#### notifyUpdate

Replaces everything in a card except its position, and restarts its duration.

```c
if (!notifyUpdate(id, &(Notification){.text = "Almost done"})) {
    // The card has ended.
}
```

You can call it as often as you like. The card changes at most five times per second, and always ends with the last update.

#### notifyGetState

Tells where a notification is.

```c
if (notifyGetState(id) == NotifyState_Visible) {
    // On screen now.
}
```

The other values are `NotifyState_Waiting` and `NotifyState_Ended`. An id is a number: there is nothing to free, and an old one is always `Ended`.

#### notifyClose

Ends a notification early. Does nothing if it has already ended.

```c
notifyClose(id);
```

#### notifySetDefaults

Gives a value to what later notifications leave out.

```c
notifySetDefaults(&(Notification){
    .title = "My homebrew",
    .position = NotifyPosition_TopCenter,
});
```

- It covers the title, icon, duration, position, maximum width and colors.
- Use `""` as the title of a notification that must have none.
- A notification with a type keeps the symbol and the accent of its type.
- `notifySetDefaults(NULL)` restores the original values.

#### notifyUseNroIcon

Makes the icon of your NRO the default one. Call it once, after `notifyInitialize` and `notifySetDefaults`.

```c
notifyUseNroIcon();
```

It adds about 19 KiB to homebrew that call it, for the JPEG decoder. In a plugin, it returns false.

#### notifyHandleCommand

Lets your plugin draw the cards of other homebrew. Call it first in the handler that you give to `pluginServiceStart`.

```c
static Result handleCommand(u32 command_id, const void* input, size_t input_size, void* output,
                            size_t* output_size, void* context) {
    if (notifyHandleCommand(command_id, input, input_size, output, output_size)) {
        return 0;
    }
    // Handle your own commands here.
    return MAKERESULT(Module_Libnx, LibnxError_BadInput);
}
```

The plugin must publish a service, with `pluginRuntimeInitializeWithService`. See the whole code in [examples/plugin/main.c](../examples/plugin/main.c).

#### notifySetLogger

Receives the library's messages. By default, it logs nothing. Call it before `notifyInitialize`.

```c
static void logMessage(const char* message) {
    // Write it where you like: a file, the screen, the network.
}

notifySetLogger(logMessage, true);
```

With `true`, you get every step. With `false`, only the failures. The library's thread calls your function, so do not block in it.

---

### Recipe: progress of a transfer

Update one card during the transfer, then turn it into the result.

```c
Notification notification = {.title = "Upload", .text = name, .progress_total = size};
const NotifyId id = notifyShow(&notification);
while (receive(&notification.progress)) {
    notifyUpdate(id, &notification);
}

const Notification done = {.title = "Upload", .text = "File received", .type = NotifyType_Success};
if (!notifyUpdate(id, &done)) {
    notifyShow(&done);
}
```

- The last lines matter: if the user closed the first card, the result appears in a new one.
- Update the card at least once per `duration_ms`, or it ends.

---

### Behavior

#### Several homebrew

Only one program can draw over the screen. The oldest running plugin that calls [notifyHandleCommand](#notifyhandlecommand) draws the cards of all homebrew, which pile up together.

- Your homebrew sends its cards to that plugin without any code on your side.
- If the plugin exits or crashes, the next one takes over. The cards of the others disappear for a moment, then come back for the rest of their time.
- If there is no such plugin, homebrew take turns on the display.
- Homebrew built with a version of the library from before `markdown` do not share their cards with newer ones: they take turns too. Rebuild them to see all cards together.
- An NRO never draws the cards of others. If it draws its own, they disappear when it exits.

#### Touch

In handheld mode, touching a card closes it, unless `ignore_touch` is set. The game or the menu behind the card receives the touch too.

#### Ultrahand

While Ultrahand runs, it holds the display, so the library hands it the notifications through files on the SD card.

- Ultrahand gets the title, text, duration, and type as a symbol. It does not get bold, italic, the icon, colors, position or progress, so put what matters in the text.
- For your homebrew, the notification has then ended: `notifyUpdate` returns false. With the recipe above, the user sees the start, then the result.

#### Limits

| Limit | Value |
| --- | --- |
| Notifications of one homebrew, waiting or on screen | 6 |
| Notifications of all homebrew, waiting or on screen | 32 |
| Longest wait before a notification is dropped | 30 seconds |
| Cards on one side of the screen, with a title and one line | 8 |

- Waiting notifications are lost when their homebrew exits.
- If a game is suspended behind the HOME Menu, the game should appear behind the card instead of the menu.
- The Capture button takes no photo of the HOME Menu while a card is visible.

---

### Troubleshooting

Start with [notifySetLogger](#notifysetlogger) to see the library's messages.

| Problem | What to check |
| --- | --- |
| `notifyShow` returns 0 | See its [possible reasons](#notifyshow) |
| Nothing appears | Your homebrew must stay open long enough: its waiting cards are lost when it exits |
| The first card of an NRO is late | Call `notifyInitialize` earlier |
| Cards have an old style | Another plugin draws them: rebuild it with the current library |

---

### Work on the library

#### Commands

| Command | What it does |
| --- | --- |
| `make` | Builds the library, the examples, the demo and two test plugins |
| `make check` | Checks the syntax |
| `make test` | Runs the library on your PC, with a fake console and several homebrew |
| `make preview` | Draws sample cards and the demo as images in `build/` |
| `make clean` | Removes `build/` |

`make test` and `make preview` need a C compiler for your PC.

#### Source files

| File | Role |
| --- | --- |
| [notify.c](../src/notify.c) | Public functions, and the library's thread |
| [outbox.c](../src/outbox.c) | The homebrew's own notifications, and its link to the plugin that draws |
| [leader.c](../src/leader.c), [stack.c](../src/stack.c) | In that plugin: the cards of all homebrew, and the rules to place them |
| [markdown.c](../src/markdown.c) | Turns the stars of a text into the marks that card.c reads |
| [protocol.h](../src/protocol.h) | Messages between homebrew |
| [screen.c](../src/screen.c), [card.c](../src/card.c) | Animations and drawing |
| [overlay.c](../src/overlay.c), [loan.c](../src/loan.c) | The screen, and the memory borrowed for it |
| [hen.c](../src/hen.c) | Finds the other homebrew through kaiHEN |
| [ultrahand.c](../src/ultrahand.c) | Hands notifications to Ultrahand |

#### Test on the console

To see two homebrew share the screen, copy both folders of `build/kaihen/plugins/` to `/kaihen/plugins/` on the SD card. Each plugin sends four notifications when it starts, including at boot, and logs to `/<name>.log`. To start one only by hand, create an empty `flags/manual.flag` in its folder.

The demo can log too, to `/sw2-notify-showcase.log`. Run `make clean`, then:

```sh
make LOG=1
```
