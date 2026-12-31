// The display of sr_esp32.h, on an esp_lcd panel. Empty for another platform, whose build may take in
// the folder.
#if defined(ESP_PLATFORM)

#include <assert.h>
#include <inttypes.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "sr_esp32.h"
#include "sr_esp32_internal.h"

static const char TAG[] = "sr_esp32";

// How long to wait for a transfer's end. A driver can hide that a bitmap wasn't sent (esp_lcd_ili9341
// returns ESP_OK), and then no end comes. A whole 480x320 frame takes 0.25 seconds at 10 MHz.
#define SENT_TIMEOUT_MS 2000

// A display's own data (sr_display_t::data), in internal RAM, as an interrupt gives the semaphore.
typedef struct
{
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    SemaphoreHandle_t sent;         // Given as each bitmap's transfer ends.
    StaticSemaphore_t sent_memory;
    bool sending;                   // Whether a bitmap's end is still to be waited for.
    bool logged;                    // Whether a failure has been logged: only the first is.
} panel_display_t;

// Every driver sends a bitmap's pixels as one transfer, whatever its size, so one call is a bitmap's
// end. The SPI IO ignores what this returns, so it asks for the task switch itself: otherwise the
// drawing task could sleep until the next tick.
static bool IRAM_ATTR panel_display_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t* event, void* data)
{
    SR_UNUSED(io);
    SR_UNUSED(event);
    panel_display_t* state = (panel_display_t*)data;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(state->sent, &woken);
    if (woken == pdTRUE) { portYIELD_FROM_ISR(); }
    return woken == pdTRUE;
}

static void panel_display_wait(sr_display_t* display)
{
    panel_display_t* state = (panel_display_t*)display->data.ptr;
    if (!state->sending) { return; }
    state->sending = false;
    if (xSemaphoreTake(state->sent, pdMS_TO_TICKS(SENT_TIMEOUT_MS)) != pdTRUE && !state->logged)
    {
        state->logged = true;
        ESP_LOGE(TAG, "the panel's IO didn't report the end of a bitmap in %d ms: further ones aren't logged", SENT_TIMEOUT_MS);
    }
}

static void panel_display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    // Rows back to back, as one transfer.
    assert(pitch == (int32_t)(sizeof(sr_pixel_t) * w));
    SR_UNUSED(pitch);
    panel_display_t* state = (panel_display_t*)display->data.ptr;
    panel_display_wait(display);
    // The end of a bitmap that was no longer waited for, or that wasn't the display's, isn't this one's.
    xSemaphoreTake(state->sent, 0);
    const esp_err_t error = esp_lcd_panel_draw_bitmap(state->panel, x, y, x + w, y + h, pixels);
    state->sending = error == ESP_OK;
    if (error != ESP_OK && !state->logged)
    {
        state->logged = true;
        ESP_LOGE(TAG, "a bitmap of %" PRIu32 " bytes wasn't sent (%s): further ones aren't logged", (uint32_t)(sizeof(sr_pixel_t) * w * h), esp_err_to_name(error));
    }
}

static void panel_display_destroy(sr_display_t* display)
{
    panel_display_t* state = (panel_display_t*)display->data.ptr;
    // The callback has the state that is freed here. ESP-IDF logs a warning that it is overwritten.
    const esp_lcd_panel_io_callbacks_t none = { .on_color_trans_done = NULL };
    esp_lcd_panel_io_register_event_callbacks(state->io, &none, NULL);
    vSemaphoreDelete(state->sent);
    heap_caps_free(state);
}

sr_display_t* sr_esp32_display_create_with_args(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel, uint16_t width, sr_esp32_display_args_t args)
{
    const uint16_t band_rows = args.band_rows != 0 ? args.band_rows : SR_ESP32_BAND_ROWS;
    const sr_allocator_t allocator = args.allocator.allocate != NULL ? args.allocator : sr_esp32_allocator();
    panel_display_t* state = (panel_display_t*)heap_caps_calloc(1, sizeof(panel_display_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (state == NULL)
    {
        ESP_LOGE(TAG, "no internal RAM for a display");
        return NULL;
    }
    state->io = io;
    state->panel = panel;
    state->sent = xSemaphoreCreateBinaryStatic(&state->sent_memory);

    sr_display_t* display = sr_display_create(width, args.height, band_rows, sr_esp32_pixel_allocator(), &panel_display_destroy, &panel_display_send, &panel_display_wait, allocator);
    if (display == NULL)
    {
        const bool banded = band_rows < args.height;
        ESP_LOGE(TAG, "no memory for a display: its pixels take %d x %" PRIu32 " bytes of internal RAM for DMA, which has %" PRIu32 " free, %" PRIu32 " in one block",
            banded ? 2 : 1, (uint32_t)(sizeof(sr_pixel_t) * width * (banded ? band_rows : args.height)),
            (uint32_t)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL), (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        vSemaphoreDelete(state->sent);
        heap_caps_free(state);
        return NULL;
    }
    display->data.ptr = state;

    const esp_lcd_panel_io_callbacks_t callbacks = { .on_color_trans_done = &panel_display_sent };
    const esp_err_t error = esp_lcd_panel_io_register_event_callbacks(io, &callbacks, state);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "the panel's IO can't report the end of a bitmap (%s)", esp_err_to_name(error));
        sr_display_destroy(display);
        return NULL;
    }

    if (!args.one_core)
    {
        if (!sr_esp32_start_worker())
        {
            ESP_LOGW(TAG, "no internal RAM for the worker thread's stack: 3D is drawn on one core");
        }
        if (sr_esp32_thread_count() > 1)
        {
            display->run = &sr_esp32_run_parallel;
            display->run_threads = sr_esp32_thread_count();
        }
    }
    return display;
}

#endif
