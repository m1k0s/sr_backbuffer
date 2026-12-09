// A board's files (files_esp32.cpp): platform_file_open and the rest, set up at start-up.
#ifndef FILES_ESP32_H
#define FILES_ESP32_H

// Maps the resource pack and mounts LittleFS, formatting it if it won't mount (a new board):
// once, before app_init. What fails, it logs, and the calls on it then fail.
void files_setup(void);

#endif
