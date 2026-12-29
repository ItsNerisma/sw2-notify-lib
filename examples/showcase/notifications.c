#include "notifications.h"

#include <stdio.h>

#define UPLOAD_SIZE 300u  // In frames: five seconds.

static NotificationCounts g_counts;

const NotificationCounts* notificationsGetCounts(void) {
    return &g_counts;
}

/* notifyShow returns 0 when this homebrew already has six notifications. */
static NotifyId show(const Notification* notification) {
    const NotifyId id = notifyShow(notification);
    if (id != 0) {
        g_counts.last = id;
        g_counts.sent_count++;
    } else {
        g_counts.refused_count++;
    }
    return id;
}

/* The icon of the NRO is a default for all notifications, not a field of one. */
static void chooseDefaultIcon(const Ui* ui) {
    static bool uses_nro_icon;
    if (uiWantsNroIcon(ui) == uses_nro_icon) {
        return;
    }
    uses_nro_icon = !uses_nro_icon;
    if (uses_nro_icon) {
        notifyUseNroIcon();
    } else {
        notifySetDefaults(NULL);
    }
}

void notificationsSend(const Ui* ui) {
    chooseDefaultIcon(ui);
    const Notification notification = uiGetNotification(ui);
    show(&notification);
}

void notificationsSendEverywhere(const Ui* ui) {
    chooseDefaultIcon(ui);
    Notification notification = uiGetNotification(ui);
    for (int i = NotifyPosition_TopRight; i <= NotifyPosition_BottomCenter; i++) {
        notification.position = (NotifyPosition)i;
        show(&notification);
    }
}

NotifyState notificationsGetLastState(void) {
    return notifyGetState(g_counts.last);
}

void notificationsCloseLast(void) {
    notifyClose(g_counts.last);
}

/* The upload: one card, updated until the end. */

static NotifyId g_upload;  // Zero when there is none.
static Notification g_upload_content;

void notificationsStartUpload(const Ui* ui) {
    if (g_upload != 0) {
        return;
    }
    chooseDefaultIcon(ui);
    g_upload_content = uiGetNotification(ui);
    g_upload_content.title = "Upload";
    g_upload_content.text = "photos.zip";
    g_upload_content.type = NotifyType_Plain;
    g_upload_content.progress_total = UPLOAD_SIZE;
    g_upload = show(&g_upload_content);
}

void notificationsContinueUpload(void) {
    if (g_upload == 0) {
        return;
    }
    g_upload_content.progress++;
    if (g_upload_content.progress < UPLOAD_SIZE) {
        char text[32];
        (void)snprintf(text, sizeof(text), "photos.zip: %u %%",
                       (unsigned)(g_upload_content.progress * 100 / UPLOAD_SIZE));
        Notification notification = g_upload_content;
        notification.text = text;  // The library copies it.
        notifyUpdate(g_upload, &notification);
        return;
    }
    Notification done = g_upload_content;
    done.text = "File received";
    done.type = NotifyType_Success;
    done.progress_total = 0;
    if (!notifyUpdate(g_upload, &done)) {
        show(&done);  // The user closed the first card.
    }
    g_upload = 0;
}
