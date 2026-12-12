#pragma once
// Ket noi ESP RainMaker: tao node, 3 thiet bi (SmartLight, SmartLight Text, SmartLight Setup)
// va bat WiFi/provisioning. Goi sau khi da khoi tao NVS.
void rm_start(void);
void rm_poll(void);

// Goi (khong can giu LOCK) khi trang thai den doi tu noi khac (web), de app RainMaker cap nhat theo.
void rm_notify_changed(void);
