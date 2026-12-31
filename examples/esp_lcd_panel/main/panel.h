#pragma once

#include <stdint.h>
#include <esp_lcd_types.h>

// What a panel's file gives main.c.
typedef struct
{
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    uint16_t width;     // In pixels, as the panel is turned.
    uint16_t height;
} panel_t;

// Starts the panel and turns it on.
panel_t panel_start(void);
