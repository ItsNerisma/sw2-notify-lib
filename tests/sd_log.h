#pragma once

/* For notifySetLogger: adds the message to /<name>.log on the SD card, after the time
 * since the console started. SD_LOG_NAME gives the name. */
void sdLog(const char* message);
