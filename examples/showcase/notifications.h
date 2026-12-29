#pragma once

#include "ui.h"

/* All that the showcase asks of the library. */

typedef struct {
    NotifyId last;
    unsigned sent_count;
    unsigned refused_count;
} NotificationCounts;

const NotificationCounts* notificationsGetCounts(void);

/* Each one sends the notification that the options describe. */
void notificationsSend(const Ui* ui);
void notificationsSendEverywhere(const Ui* ui);

/* Starts a fake upload, unless there is one. Call notificationsContinueUpload for each frame. */
void notificationsStartUpload(const Ui* ui);
void notificationsContinueUpload(void);

NotifyState notificationsGetLastState(void);
void notificationsCloseLast(void);
