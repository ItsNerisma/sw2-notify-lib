#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "notify.h"

/* The screen of the showcase: options for a notification, the code that sends it, and
 * buttons. Uses no console API, so that `make preview` can draw it on a PC. */

#define UI_WIDTH_PX 1280u
#define UI_HEIGHT_PX 720u

typedef enum {
    UiRow_Position,
    UiRow_Type,
    UiRow_Icon,
    UiRow_Title,
    UiRow_Text,
    UiRow_Duration,
    UiRow_Width,
    UiRow_Colors,
    UiRow_Touch,
    UiRow_Count,
} UiRow;

/* In the order of the buttons. */
typedef enum {
    UiAction_Send,
    UiAction_Everywhere,
    UiAction_Upload,
    UiAction_Close,
    UiAction_Quit,
    UiAction_None,
} UiAction;

typedef struct {
    UiRow row;
    uint32_t choices[UiRow_Count];
    char status[128];  // At the bottom of the screen.
    // Where the last touch was, to check that it is under the finger. Not drawn at 0, 0.
    uint32_t touch_x_px;
    uint32_t touch_y_px;
} Ui;

/* Adds a font, whose data must stay valid. A character comes from the first that has it. */
bool uiAddFont(const uint8_t* data);

/* Selects another row, or changes the choice of the selected one, by 1 or -1. Both go
 * back to the first after the last. */
void uiMove(Ui* ui, int step);
void uiChange(Ui* ui, int step);

/* Selects or changes what is at this point. Returns the action of a button there. */
UiAction uiTouch(Ui* ui, uint32_t x_px, uint32_t y_px);

/* Returns the notification that the options describe, valid until the next call. */
Notification uiGetNotification(const Ui* ui);

/* Returns whether notifications use the icon of the NRO. */
bool uiWantsNroIcon(const Ui* ui);

/* Draws everything, as opaque RGBA8 pixels stored row by row. */
void uiDraw(const Ui* ui, uint32_t* pixels, size_t stride_px);
