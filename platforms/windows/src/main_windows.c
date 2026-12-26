// The Windows platform layer for an app (app.h; apps/demo/app.c is the test app), on Win32 and
// GDI alone: the entry point and its loop, a window that shows the display's frames, and
// events (app_event): keyboard and mouse input, the clipboard, the power (GetSystemPowerStatus)
// and the window's lifecycle (resized, minimised, focus, closed). The clock and the thread pool
// are platform_windows.c's.
//
// main() asks the app how it wants its display (app_configure), makes the window and the
// display from that and gives it to the app (app_init), then runs the loop: it hands the app
// the messages Windows has queued, waits (with vsync, until the desktop compositor's next
// refresh, still handing it messages as they come), then has the app draw a frame
// (app_frame). While the window is being moved or resized, Windows runs a loop of its own, so
// a timer draws frames meanwhile.
//
// The display (sr_display_create) sends each frame, or each band of it, into one of two
// buffers of 32-bit pixels (0x00RRGGBB, a top-down DIB; converted from 565 ones on the
// platform's threads, desktop_convert, unless the build is SR_PIXEL_XRGB8888). Once its last row is in, the presenter, a thread of its own,
// has GDI stretch it into the window (StretchDIBits: nearest at a whole number of pixels,
// HALFTONE when smaller) while the app draws the next frame into the other buffer; the next
// frame's present waits for it: in the Windows VM, that took a scaled present's 0.8 ms off an
// 11 ms frame with vsync off. The buffer last presented keeps its frame, so the window can be
// repainted without the app. The config's resize mode picks what resizing the window does,
// as on macOS and Linux:
// - APP_RESIZE_FIXED: the backbuffer keeps its size and is shown at the largest whole number
//   of screen pixels per pixel that fits the window (or smoothly down, if even 1 doesn't),
//   centred on black.
// - APP_RESIZE_FOLLOW: the backbuffer takes the window's size divided by the pixel size
//   (sr_display_resize, between frames), shown at the pixel size.
// The pixel size is the config's, then Ctrl-0 to 4's (set_pixel_size), as macOS's View menu: 0,
// automatic, is the scale of the monitor the window is on, and changes with it.
// The process is per-monitor DPI aware, so a window pixel is a screen pixel.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "platform.h"
#include "platform_desktop.h"
#include "config.h"

// What paint shows: the first width by height pixels of a frame frame_width pixels a row, in
// a window of this size, where layout says.
typedef struct
{
    const uint32_t* frame;              // NULL for none yet
    uint32_t frame_width;
    uint32_t width;
    uint32_t height;
    desktop_layout_t layout;
    uint32_t window_width;
    uint32_t window_height;
    bool clear;                         // paint the bars around the frame black
} present_job_t;

static struct
{
    HWND window;
    DWORD style;
    DWORD ex_style;

    // The app's name (desktop_app_name) and configuration.
    char name[256];
    bool vsync;
    bool follow;
    uint32_t chosen_pixel_size;         // the config's or the keys', 0 for automatic: see pixel_size_at

    // Vsync (wait_for_refresh).
    HANDLE refresh_timer;
    uint64_t last_refresh;              // the refresh the last frame waited for, in performance counter ticks

    // The display, and the frame it is sent into.
    sr_display_t* display_sr;
    uint32_t width;                     // the backbuffer's size
    uint32_t height;
    uint32_t* frames[2];                // the frames, 0x00RRGGBB, frame_width pixels a row: one sent into while the other is shown
    uint32_t frame_width;               // their size: the most each can hold
    uint32_t frame_height;
    uint32_t frame_next;                // the one the next frame is sent into
    bool frame_whole;                   // the other holds a whole frame, which a repaint can show

    // The presenter.
    HANDLE present_thread;              // NULL if it couldn't start: frames are presented on the app's thread
    HANDLE present_start;
    HANDLE present_done;
    present_job_t present_job;
    bool presenting;                    // a job has been started and not waited for

    // Where the frame is shown in the window.
    uint32_t window_width;              // the window's client area
    uint32_t window_height;
    desktop_layout_t layout;            // from layout
    bool clear;                         // paint the bars around the frame black (its layout changed)
    bool zoomed;                        // maximised: the pixel size scales the frame within it

    // Input.
    uint32_t buttons_down;              // a bit per app_mouse_button_t: the mouse is captured while any is down
    desktop_clicks_t clicks;            // Windows only tells double clicks
    WCHAR high_surrogate;               // the first half of a character typed as two WM_CHARs

    char* paste_text;                   // the text last got from the clipboard

    bool sizing;                        // in Windows's loop for moving or resizing the window
    bool in_frame;                      // in app_frame
    bool suspended;                     // minimised: no frames
    bool quitting;                      // the app called platform_quit
    bool closed;                        // the display is being destroyed: no more events
    bool started;                       // app_init has returned: focus changes reach the app
    bool focused;                       // the window has the keyboard focus, which it gets before app_init
} w;

static void present_wait(void);

// Makes the frame buffers at least this size, keeping nothing of what they held.
static bool frame_reserve(uint32_t width, uint32_t height)
{
    if (w.frames[0] != NULL && width <= w.frame_width && height <= w.frame_height)
    {
        return true;
    }
    uint32_t* frames[2];
    frames[0] = (uint32_t*)malloc(sizeof(uint32_t) * width * height);
    frames[1] = frames[0] != NULL ? (uint32_t*)malloc(sizeof(uint32_t) * width * height) : NULL;
    if (frames[1] == NULL)
    {
        free(frames[0]);
        return false;
    }
    present_wait();
    for (uint32_t i = 0; i < 2; ++i)
    {
        free(w.frames[i]);
        w.frames[i] = frames[i];
    }
    w.frame_width = width;
    w.frame_height = height;
    w.frame_whole = false;
    return true;
}

// How many screen pixels across each backbuffer pixel takes on a monitor of this DPI (96 a
// logical pixel, 192 at 200%).
static uint32_t pixel_size_at(UINT dpi)
{
    return desktop_pixel_size(w.chosen_pixel_size, (float)dpi / 96.0f);
}

// Works out where the frame is shown in the window (and with APP_RESIZE_FOLLOW, the size the
// backbuffer should have): with APP_RESIZE_FIXED, at no more than the pixel size while the
// window is maximised.
static void layout(void)
{
    const uint32_t pixel_size = pixel_size_at(GetDpiForWindow(w.window));
    desktop_layout(&w.layout, w.window_width, w.window_height, w.width, w.height, pixel_size, w.follow, w.zoomed ? pixel_size : 0);
    w.clear = true;
}

// APP_RESIZE_FOLLOW: gives the display the size layout worked out, if it has changed, between
// frames. The frame buffer only grows, to the next multiple of 256 pixels each way, so that
// dragging the window's edge only makes a new one now and then.
static void apply_size(void)
{
    const uint32_t width = w.layout.target_width;
    const uint32_t height = w.layout.target_height;
    if (width == w.width && height == w.height)
    {
        return;
    }
    if (!frame_reserve(desktop_grow(width, w.frame_width), desktop_grow(height, w.frame_height)) || !sr_display_resize(w.display_sr, (uint16_t)width, (uint16_t)height))
    {
        return;
    }
    w.width = width;
    w.height = height;
    w.frame_whole = false;
    desktop_event(&(app_event_t){ .resize = { APP_EVENT_RESIZED, (uint16_t)w.width, (uint16_t)w.height } });
}

// Paints the window: the bars around the frame (if clear), and the frame, scaled and centred
// (see layout).
static void paint(HDC dc, const present_job_t* job)
{
    const desktop_layout_t* l = &job->layout;
    if (job->clear)
    {
        RECT client = { 0, 0, (LONG)job->window_width, (LONG)job->window_height };
        SaveDC(dc);
        if (job->frame != NULL)
        {
            ExcludeClipRect(dc, l->shown_x, l->shown_y, l->shown_x + (int)l->shown_width, l->shown_y + (int)l->shown_height);
        }
        FillRect(dc, &client, (HBRUSH)GetStockObject(BLACK_BRUSH));
        RestoreDC(dc, -1);
    }
    if (job->frame == NULL)
    {
        return;
    }
    // The frame's first height rows are a top-down DIB of their own, frame_width pixels a row.
    BITMAPINFO info;
    memset(&info, 0, sizeof(info));
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = (LONG)job->frame_width;
    info.bmiHeader.biHeight = -(LONG)job->height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    if (l->scale >= 1.0f)
    {
        SetStretchBltMode(dc, COLORONCOLOR);
    }
    else
    {
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
    }
    StretchDIBits(dc, l->shown_x, l->shown_y, (int)l->shown_width, (int)l->shown_height, 0, 0, (int)job->width, (int)job->height, job->frame, &info, DIB_RGB_COLORS, SRCCOPY);
}

// What paint shows now: the frame last presented, as the window is laid out now, with the bars
// if everything, or if the layout has changed since they were last painted.
static void present_job(present_job_t* job, bool everything)
{
    job->frame = w.frame_whole ? w.frames[w.frame_next ^ 1] : NULL;
    job->frame_width = w.frame_width;
    job->width = w.width;
    job->height = w.height;
    job->layout = w.layout;
    job->window_width = w.window_width;
    job->window_height = w.window_height;
    job->clear = everything || w.clear;
    w.clear = false;
}

// The presenter's thread runs until the process exits: nothing needs it stopped before then.
static DWORD WINAPI presenter(LPVOID data)
{
    SR_UNUSED(data);
    for (;;)
    {
        WaitForSingleObject(w.present_start, INFINITE);
        HDC dc = GetDC(w.window);
        paint(dc, &w.present_job);
        ReleaseDC(w.window, dc);
        ReleaseSemaphore(w.present_done, 1, NULL);
    }
}

// Waits until the frame last presented has been painted: then the frame buffers are the app's
// thread's until the next start.
static void present_wait(void)
{
    if (w.presenting && w.present_thread != NULL)
    {
        WaitForSingleObject(w.present_done, INFINITE);
    }
    w.presenting = false;
}

// Starts presenting the frame just sent, as the window is laid out now, once the last has been:
// on the presenter's thread, or without one, before returning. The next frame goes into the
// other buffer.
static void present_start(void)
{
    present_wait();
    w.frame_next ^= 1;
    w.frame_whole = true;
    present_job(&w.present_job, false);
    w.presenting = true;
    if (w.present_thread != NULL)
    {
        ReleaseSemaphore(w.present_start, 1, NULL);
    }
    else
    {
        HDC dc = GetDC(w.window);
        paint(dc, &w.present_job);
        ReleaseDC(w.window, dc);
    }
}

// The display

static void display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x0, int16_t y0, uint16_t width, uint16_t height)
{
    SR_UNUSED(display);
    // Not the buffer the presenter may be showing.
    uint32_t* frame = w.frames[w.frame_next] + (size_t)w.frame_width * (uint32_t)y0 + x0;
    desktop_convert((uint8_t*)frame, 4 * (size_t)w.frame_width, pixels, pitch, width, height, 0, false);
    if (y0 + height < (int32_t)w.height)
    {
        return;
    }
    present_start();
}

static void display_destroy(sr_display_t* display)
{
    SR_UNUSED(display);
    present_wait();
    w.closed = true;                    // destroying the window sends it messages (losing focus)
    DestroyWindow(w.window);
    w.window = NULL;
    for (uint32_t i = 0; i < 2; ++i)
    {
        free(w.frames[i]);
        w.frames[i] = NULL;
    }
    w.display_sr = NULL;
}

// Converts UTF-8 (length bytes, or nul terminated if length is -1) to UTF-16, nul terminated,
// in memory to free; NULL if it can't.
static WCHAR* utf8_to_utf16(const char* text, int length)
{
    const int count = MultiByteToWideChar(CP_UTF8, 0, text, length, NULL, 0);
    WCHAR* wide = (WCHAR*)malloc(sizeof(WCHAR) * ((size_t)count + 1));
    if (wide == NULL)
    {
        return NULL;
    }
    MultiByteToWideChar(CP_UTF8, 0, text, length, wide, count);
    wide[count] = 0;
    return wide;
}

// The window's size for a client area of this size, at its DPI.
static SIZE window_size(uint32_t client_width, uint32_t client_height, UINT dpi)
{
    RECT rect = { 0, 0, (LONG)client_width, (LONG)client_height };
    AdjustWindowRectExForDpi(&rect, w.style, FALSE, w.ex_style, dpi);
    const SIZE size = { rect.right - rect.left, rect.bottom - rect.top };
    return size;
}

// The client area for the pixel size, or the largest that fits in a monitor's work area (the
// screen less the taskbar) with room for the window's frame at a DPI.
static void window_fit(const RECT* work, UINT dpi, uint32_t* client_width, uint32_t* client_height)
{
    const SIZE frame = window_size(0, 0, dpi);
    const uint32_t work_width = (uint32_t)(work->right - work->left);
    const uint32_t work_height = (uint32_t)(work->bottom - work->top);
    const uint32_t screen_width = work_width > (uint32_t)frame.cx ? work_width - (uint32_t)frame.cx : 1;
    const uint32_t screen_height = work_height > (uint32_t)frame.cy ? work_height - (uint32_t)frame.cy : 1;
    desktop_window_size(w.width, w.height, pixel_size_at(dpi), screen_width, screen_height, client_width, client_height);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

// Makes the window and the display, from the app's config.
static sr_display_t* create_display(const app_config_t* config)
{
    uint32_t width, height;
    desktop_config_size(config, &width, &height);
    w.width = width;
    w.height = height;
    if (!frame_reserve(width, height))
    {
        return NULL;
    }

    // The window at the pixel size, or at the largest that fits in the primary monitor's work
    // area (the screen less the taskbar), with room for its frame.
    w.style = WS_OVERLAPPEDWINDOW;
    w.ex_style = 0;
    const POINT origin = { 0, 0 };
    MONITORINFO monitor = { .cbSize = sizeof(MONITORINFO) };
    GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const UINT dpi = GetDpiForSystem();
    const int32_t work_width = monitor.rcWork.right - monitor.rcWork.left;
    const int32_t work_height = monitor.rcWork.bottom - monitor.rcWork.top;
    window_fit(&monitor.rcWork, dpi, &w.window_width, &w.window_height);

    const HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW window_class;
    memset(&window_class, 0, sizeof(window_class));
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = &window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    // The app's icon (resource 1, assets/backbuffer.rc), at the sizes the title bar and
    // Alt-Tab show.
    window_class.hIcon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    window_class.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    // The class by the app's name, whatever its title.
    WCHAR* class_name = utf8_to_utf16(w.name, -1);
    window_class.lpszClassName = class_name != NULL ? class_name : L"app";
    RegisterClassExW(&window_class);

    WCHAR* title = utf8_to_utf16(config->title, -1);
    const SIZE outer = window_size(w.window_width, w.window_height, dpi);
    const int32_t left = monitor.rcWork.left + (work_width - outer.cx) / 2;
    const int32_t top = monitor.rcWork.top + (work_height - outer.cy) / 2;
    w.window = CreateWindowExW(w.ex_style, window_class.lpszClassName, title != NULL ? title : L"", w.style,
                               left > monitor.rcWork.left ? left : monitor.rcWork.left, top > monitor.rcWork.top ? top : monitor.rcWork.top,
                               outer.cx, outer.cy, NULL, NULL, instance, NULL);
    free(title);
    free(class_name);
    if (w.window == NULL)
    {
        return NULL;
    }
    RECT client;
    GetClientRect(w.window, &client);
    w.window_width = (uint32_t)client.right;
    w.window_height = (uint32_t)client.bottom;
    layout();

    sr_display_t* display = sr_display_create((uint16_t)width, (uint16_t)height, config->band_rows, config->allocator, &display_destroy, &display_send, NULL, config->allocator);
    if (display == NULL)
    {
        return NULL;
    }
    // 3D drawn into the display shares its work between the pool's threads.
    display->run = &platform_run_parallel;
    display->run_threads = platform_thread_count();
    display->rotation = config->rotation;
    w.display_sr = display;
    ShowWindow(w.window, SW_SHOWNORMAL);
    return display;
}

// Has the app draw a frame, giving it the window's size first with APP_RESIZE_FOLLOW.
static void run_frame(void)
{
    if (w.in_frame || w.suspended || w.quitting)
    {
        return;
    }
    w.in_frame = true;
    if (w.follow)
    {
        apply_size();
    }
    SR_PROBE_BEGIN(frame);
    app_frame();
    SR_PROBE_END(frame);
    desktop_frame_end();
    w.in_frame = false;
}

// Events

// The app_key_t of a key, or -1: by its virtual key, which the keyboard layout gives letters,
// except for the digits of the main keyboard's number row, which go by where they are (the
// scan code), as what the layout puts on them varies (AZERTY's are shifted).
static int32_t key_app_key(WPARAM key, LPARAM lparam)
{
    const uint32_t scan = (uint32_t)(lparam >> 16) & 0xffu;
    const bool extended = (lparam & (1 << 24)) != 0;
    if (!extended && scan >= 0x02 && scan <= 0x0b)
    {
        return scan == 0x0b ? APP_KEY_0 : APP_KEY_0 + (int32_t)(scan - 1);
    }
    switch (key)
    {
    case VK_SHIFT: return APP_KEY_SHIFT;
    case VK_CONTROL: return APP_KEY_CONTROL;
    case VK_MENU: return APP_KEY_ALT;
    case VK_ESCAPE: return APP_KEY_ESCAPE;
    case VK_RETURN: return APP_KEY_ENTER;
    case VK_TAB: return APP_KEY_TAB;
    case VK_BACK: return APP_KEY_BACKSPACE;
    case VK_DELETE: return APP_KEY_DELETE;
    case VK_SPACE: return APP_KEY_SPACE;
    case VK_LEFT: return APP_KEY_LEFT;
    case VK_RIGHT: return APP_KEY_RIGHT;
    case VK_UP: return APP_KEY_UP;
    case VK_DOWN: return APP_KEY_DOWN;
    case VK_HOME: return APP_KEY_HOME;
    case VK_END: return APP_KEY_END;
    case VK_PRIOR: return APP_KEY_PAGE_UP;
    case VK_NEXT: return APP_KEY_PAGE_DOWN;
    default:
        if (key >= 'A' && key <= 'Z') { return APP_KEY_A + (int32_t)(key - 'A'); }
        if (key >= VK_F1 && key <= VK_F12) { return APP_KEY_F1 + (int32_t)(key - VK_F1); }
        return -1;
    }
}

// Sends what WM_CHAR types, as code points: a character outside the BMP comes as two, a
// surrogate pair. Control characters (Ctrl with a letter, say) aren't text.
static void key_text(WCHAR unit)
{
    uint32_t c = unit;
    if (unit >= 0xd800 && unit < 0xdc00)
    {
        w.high_surrogate = unit;
        return;
    }
    if (unit >= 0xdc00 && unit < 0xe000)
    {
        if (w.high_surrogate == 0) { return; }
        c = 0x10000u + (((uint32_t)w.high_surrogate - 0xd800u) << 10) + ((uint32_t)unit - 0xdc00u);
    }
    w.high_surrogate = 0;
    if (c >= 0x20 && c != 0x7f)
    {
        desktop_event(&(app_event_t){ .text = { APP_EVENT_TEXT, c } });
    }
}

static void mouse_button(app_mouse_button_t button, bool down, LPARAM lparam)
{
    const int32_t x = GET_X_LPARAM(lparam);
    const int32_t y = GET_Y_LPARAM(lparam);
    if (down)
    {
        // A press soon after the last, near it, is the next click: Windows only tells double
        // clicks.
        desktop_click(&w.clicks, button, (uint32_t)GetMessageTime(), x, y, GetDoubleClickTime(), GetSystemMetrics(SM_CXDOUBLECLK) / 2, GetSystemMetrics(SM_CYDOUBLECLK) / 2);
        // Captured while any button is down, so that a drag outside the window carries on.
        if (w.buttons_down == 0) { SetCapture(w.window); }
        w.buttons_down |= 1u << button;
    }
    else
    {
        w.buttons_down &= ~(1u << button);
        if (w.buttons_down == 0) { ReleaseCapture(); }
    }
    int32_t bx, by;
    desktop_layout_point(&w.layout, (float)x, (float)y, &bx, &by);
    desktop_event(&(app_event_t){ .mouse_button = { down ? APP_EVENT_MOUSE_DOWN : APP_EVENT_MOUSE_UP, bx, by, button, w.clicks.count } });
}

// Sizes the window for the backbuffer at the pixel size, or the largest that fits in its
// monitor's work area, keeping its top left corner where it is within that, unless it is
// maximised.
static void fit_window(void)
{
    if (w.zoomed)
    {
        return;
    }
    MONITORINFO monitor = { .cbSize = sizeof(MONITORINFO) };
    GetMonitorInfoW(MonitorFromWindow(w.window, MONITOR_DEFAULTTONEAREST), &monitor);
    const UINT dpi = GetDpiForWindow(w.window);
    uint32_t client_width, client_height;
    window_fit(&monitor.rcWork, dpi, &client_width, &client_height);
    const SIZE outer = window_size(client_width, client_height, dpi);
    RECT rect;
    GetWindowRect(w.window, &rect);
    int32_t left = rect.left;
    int32_t top = rect.top;
    if (left + outer.cx > monitor.rcWork.right) { left = monitor.rcWork.right - outer.cx; }
    if (top + outer.cy > monitor.rcWork.bottom) { top = monitor.rcWork.bottom - outer.cy; }
    if (left < monitor.rcWork.left) { left = monitor.rcWork.left; }
    if (top < monitor.rcWork.top) { top = monitor.rcWork.top; }
    SetWindowPos(w.window, NULL, left, top, outer.cx, outer.cy, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Ctrl-0 to 4 (the number row's, wherever the layout puts the digits): the pixel size, 0 for
// automatic (pixel_size_at). With APP_RESIZE_FIXED this sizes the window for it (fit_window),
// unless the window is maximised: that it keeps, and shows the frame at the pixel size (or less,
// if that doesn't fit), centred. With APP_RESIZE_FOLLOW it changes the backbuffer's size, not the
// window's.
static void set_pixel_size(uint32_t size)
{
    w.chosen_pixel_size = size;
    layout();
    if (!w.follow)
    {
        fit_window();
    }
}

// The pixel size a key message chooses (see set_pixel_size), or -1 if it isn't one of those
// keys: Ctrl without Alt (AltGr is both), so that AltGr's characters stay text.
static int32_t key_pixel_size(LPARAM lparam)
{
    const uint32_t scan = (uint32_t)(lparam >> 16) & 0xffu;
    const bool extended = (lparam & (1 << 24)) != 0;
    // The row's scan codes are 1 to 9, then 0.
    const int32_t size = scan == 0x0b ? 0 : (int32_t)scan - 1;
    if (extended || scan < 0x02 || size > DESKTOP_PIXEL_SIZE_MAX || GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_MENU) < 0)
    {
        return -1;
    }
    return size;
}

static void set_suspended(bool hidden)
{
    if (hidden == w.suspended) { return; }
    w.suspended = hidden;
    desktop_event(&(app_event_t){ .type = hidden ? APP_EVENT_SUSPENDED : APP_EVENT_RESUMED });
}

// The timer that draws frames while Windows runs its own loop to move or resize the window.
#define SIZING_TIMER 1

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (w.closed)
    {
        return DefWindowProcW(window, message, wparam, lparam);
    }
    switch (message)
    {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
    {
        const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        const bool repeat = down && (lparam & (1 << 30)) != 0;
        // The pixel size's keys are the platform's, as they are the View menu's on macOS.
        const int32_t pixel_size = message == WM_KEYDOWN || message == WM_KEYUP ? key_pixel_size(lparam) : -1;
        if (pixel_size >= 0)
        {
            if (down && !repeat) { set_pixel_size((uint32_t)pixel_size); }
            return 0;
        }
        const int32_t key = key_app_key(wparam, lparam);
        if (key >= 0)
        {
            desktop_event(&(app_event_t){ .key = { down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, (app_key_t)key, repeat } });
        }
        // Alt's keys still go to Windows, for Alt-F4 (WM_CLOSE).
        if (message == WM_SYSKEYDOWN || message == WM_SYSKEYUP) { break; }
        return 0;
    }
    case WM_CHAR:
        key_text((WCHAR)wparam);
        return 0;
    case WM_SYSCHAR:
        // Alt with a key: Alt-Space opens the window menu; others would only beep.
        if (wparam == ' ') { break; }
        return 0;
    case WM_SYSCOMMAND:
        // Alt or F10 alone would put the keyboard in the window menu, which this window
        // doesn't show: they stay keys.
        if ((wparam & 0xfff0) == SC_KEYMENU && lparam == 0) { return 0; }
        break;
    case WM_LBUTTONDOWN: mouse_button(APP_MOUSE_LEFT, true, lparam); return 0;
    case WM_LBUTTONUP: mouse_button(APP_MOUSE_LEFT, false, lparam); return 0;
    case WM_MBUTTONDOWN: mouse_button(APP_MOUSE_MIDDLE, true, lparam); return 0;
    case WM_MBUTTONUP: mouse_button(APP_MOUSE_MIDDLE, false, lparam); return 0;
    case WM_RBUTTONDOWN: mouse_button(APP_MOUSE_RIGHT, true, lparam); return 0;
    case WM_RBUTTONUP: mouse_button(APP_MOUSE_RIGHT, false, lparam); return 0;
    case WM_CAPTURECHANGED:
        w.buttons_down = 0;
        return 0;
    case WM_MOUSEMOVE:
    {
        int32_t x, y;
        desktop_layout_point(&w.layout, (float)GET_X_LPARAM(lparam), (float)GET_Y_LPARAM(lparam), &x, &y);
        desktop_event(&(app_event_t){ .mouse_move = { APP_EVENT_MOUSE_MOVE, x, y } });
        return 0;
    }
    case WM_MOUSEWHEEL:
    {
        // A notch is WHEEL_DELTA, positive turned away from the user; finer wheels send less.
        const float notches = (float)GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA;
        if ((GET_KEYSTATE_WPARAM(wparam) & MK_CONTROL) != 0)
        {
            // A precision touchpad's pinch arrives as this, Ctrl with the wheel, so it is a
            // zoom, with spreading as turning away: a tenth larger a notch, and smaller by as
            // much the other way, so that a notch each way cancels.
            const float scale = notches >= 0.0f ? 1.0f + notches / 10 : 1.0f / (1.0f - notches / 10);
            desktop_event(&(app_event_t){ .zoom = { APP_EVENT_ZOOM, scale } });
            return 0;
        }
        desktop_event(&(app_event_t){ .scroll = { APP_EVENT_SCROLL, 0.0f, notches } });
        return 0;
    }
    case WM_MOUSEHWHEEL:
        // Positive tilted to the right.
        desktop_event(&(app_event_t){ .scroll = { APP_EVENT_SCROLL, (float)GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA, 0.0f } });
        return 0;
    case WM_SIZE:
        if (wparam == SIZE_MINIMIZED)
        {
            set_suspended(true);
            return 0;
        }
        set_suspended(false);
        if ((uint32_t)LOWORD(lparam) != w.window_width || (uint32_t)HIWORD(lparam) != w.window_height || (wparam == SIZE_MAXIMIZED) != w.zoomed)
        {
            w.window_width = LOWORD(lparam);
            w.window_height = HIWORD(lparam);
            w.zoomed = wparam == SIZE_MAXIMIZED;
            layout();
        }
        return 0;
    case WM_ENTERSIZEMOVE:
        w.sizing = true;
        SetTimer(window, SIZING_TIMER, USER_TIMER_MINIMUM, NULL);
        return 0;
    case WM_EXITSIZEMOVE:
        w.sizing = false;
        KillTimer(window, SIZING_TIMER);
        return 0;
    case WM_TIMER:
        if (wparam == SIZING_TIMER && w.sizing) { run_frame(); }
        return 0;
    case WM_GETMINMAXINFO:
    {
        // At least half a screen pixel per backbuffer pixel, or with APP_RESIZE_FOLLOW, 160x120.
        MINMAXINFO* info = (MINMAXINFO*)lparam;
        const SIZE size = window_size(w.follow ? 160 : (w.width + 1) / 2, w.follow ? 120 : (w.height + 1) / 2, GetDpiForWindow(window));
        info->ptMinTrackSize.x = size.cx;
        info->ptMinTrackSize.y = size.cy;
        return 0;
    }
    case WM_DPICHANGED:
    {
        // Moved to a monitor of another scale: take the size Windows suggests for it, and lay
        // out for the automatic pixel size there even if that is the size the window had.
        const RECT* rect = (const RECT*)lparam;
        SetWindowPos(window, NULL, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;                       // painted with the frame
    case WM_PAINT:
    {
        PAINTSTRUCT paint_struct;
        HDC dc = BeginPaint(window, &paint_struct);
        present_wait();
        present_job_t job;
        present_job(&job, true);
        paint(dc, &job);
        EndPaint(window, &paint_struct);
        return 0;
    }
    case WM_SETFOCUS:
        w.focused = true;
        if (w.started)
        {
            desktop_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
        }
        return 0;
    case WM_KILLFOCUS:
        w.high_surrogate = 0;
        w.focused = false;
        if (w.started)
        {
            desktop_event(&(app_event_t){ .type = APP_EVENT_UNFOCUSED });
        }
        return 0;
    case WM_CLOSE:
        desktop_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

// Hands the app the messages Windows has queued.
static void pump_messages(void)
{
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

// Vsync: waits until the compositor's next refresh after the last frame's, handing the app
// messages as they come. DwmFlush would wait for it too, but after a frame drawn with GDI it
// waited for two (31 fps on a 64 Hz desktop), and handles no messages meanwhile; so frames are
// paced to the times the compositor gives instead, on a high-resolution timer. Without its
// timing (no compositor), a 60th of a second after the last.
static void wait_for_refresh(void)
{
    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    DWM_TIMING_INFO timing;
    memset(&timing, 0, sizeof(timing));
    timing.cbSize = sizeof(timing);
    uint64_t period = (uint64_t)frequency.QuadPart / 60;
    uint64_t next = w.last_refresh + period;
    if (SUCCEEDED(DwmGetCompositionTimingInfo(NULL, &timing)) && timing.qpcRefreshPeriod != 0)
    {
        // The first refresh from now on, but not the one the last frame waited for.
        period = timing.qpcRefreshPeriod;
        next = timing.qpcVBlank;
        if (next <= (uint64_t)now.QuadPart) { next += ((uint64_t)now.QuadPart - next) / period * period + period; }
        if (next < w.last_refresh + period / 2) { next += period; }
    }
    if (next <= (uint64_t)now.QuadPart || next > (uint64_t)now.QuadPart + 4 * period)
    {
        next = (uint64_t)now.QuadPart;  // late (or the clock was out): draw now
    }
    w.last_refresh = next;
    while (!w.quitting && !w.suspended)
    {
        QueryPerformanceCounter(&now);
        if ((uint64_t)now.QuadPart >= next)
        {
            return;
        }
        // In 100 ns units, negative for a time relative to now.
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)((next - (uint64_t)now.QuadPart) * 10000000u / (uint64_t)frequency.QuadPart) - 1;
        SetWaitableTimer(w.refresh_timer, &due, 0, NULL, NULL, FALSE);
        if (MsgWaitForMultipleObjects(1, &w.refresh_timer, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        {
            pump_messages();
        }
    }
}

// Platform

void platform_screen(platform_screen_t* screen)
{
    screen->scale = w.layout.scale;
    screen->inset_left = 0;
    screen->inset_top = 0;
    screen->inset_right = 0;
    screen->inset_bottom = 0;
    screen->rotation = w.display_sr != NULL ? w.display_sr->rotation : sr_display_rotation_0;
}

// By 90 or 270 degrees, exchanges the backbuffer's width and height (as apply_size changes
// them) and sizes the window for them. With APP_RESIZE_FOLLOW the backbuffer then follows the
// window as ever.
bool platform_set_rotation(sr_display_rotation_t rotation)
{
    assert(w.display_sr != NULL);
    const sr_display_rotation_t previous = w.display_sr->rotation;
    // Before the resize event, which may ask platform_screen.
    w.display_sr->rotation = rotation;
    if (!desktop_rotation_exchanges(previous, rotation))
    {
        return true;
    }
    const uint32_t width = w.height;
    const uint32_t height = w.width;
    w.layout.target_width = width;
    w.layout.target_height = height;
    apply_size();
    if (w.width != width || w.height != height)
    {
        w.display_sr->rotation = previous;
        layout();
        return false;
    }
    layout();
    fit_window();
    return true;
}

void platform_quit(void)
{
    w.quitting = true;
}

// For the app's thread, which the system asks while it runs.
void platform_keep_screen_on(bool on)
{
    SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED : ES_CONTINUOUS);
}

// Windows says whether AC is online, whether there is a battery and whether it is charging, and
// its charge, each of which it can say it doesn't know (255); not its voltage.
bool platform_power(platform_power_t* power)
{
    assert(power != NULL);
    SYSTEM_POWER_STATUS status;
    if (!GetSystemPowerStatus(&status))
    {
        return false;
    }
    const bool known = status.BatteryFlag != 255;
    const bool battery = known && (status.BatteryFlag & 128) == 0;
    platform_power_source_t source = PLATFORM_POWER_UNKNOWN;
    if (battery && (status.BatteryFlag & 8) != 0)
    {
        source = PLATFORM_POWER_CHARGING;
    }
    else if (status.ACLineStatus == 1 || (known && !battery))
    {
        source = PLATFORM_POWER_EXTERNAL;
    }
    else if (status.ACLineStatus == 0 && battery)
    {
        source = PLATFORM_POWER_BATTERY;
    }
    power->source = source;
    power->battery_percent = (int8_t)(battery && status.BatteryLifePercent <= 100 ? status.BatteryLifePercent : -1);
    power->battery_millivolts = 0;
    return true;
}

void platform_clipboard_set(const char* text, uint32_t length)
{
    const int count = MultiByteToWideChar(CP_UTF8, 0, text, (int)length, NULL, 0);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(WCHAR) * ((size_t)count + 1));
    if (memory == NULL)
    {
        return;
    }
    WCHAR* wide = (WCHAR*)GlobalLock(memory);
    MultiByteToWideChar(CP_UTF8, 0, text, (int)length, wide, count);
    wide[count] = 0;
    GlobalUnlock(memory);
    if (!OpenClipboard(w.window))
    {
        GlobalFree(memory);
        return;
    }
    EmptyClipboard();
    if (SetClipboardData(CF_UNICODETEXT, memory) == NULL)
    {
        GlobalFree(memory);             // the clipboard didn't take it
    }
    CloseClipboard();
}

// The text stays the platform's until the next call. Windows's line ends (CR LF) come as LF,
// as the other platforms' do.
const char* platform_clipboard_get(uint32_t* length)
{
    *length = 0;
    if (!OpenClipboard(w.window))
    {
        return NULL;
    }
    const char* result = NULL;
    HANDLE memory = GetClipboardData(CF_UNICODETEXT);
    const WCHAR* wide = memory != NULL ? (const WCHAR*)GlobalLock(memory) : NULL;
    if (wide != NULL)
    {
        const int count = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
        free(w.paste_text);
        w.paste_text = count > 0 ? (char*)malloc((size_t)count) : NULL;
        if (w.paste_text != NULL)
        {
            WideCharToMultiByte(CP_UTF8, 0, wide, -1, w.paste_text, count, NULL, NULL);
            uint32_t kept = 0;
            for (int i = 0; i < count - 1; ++i)
            {
                if (w.paste_text[i] == '\r' && w.paste_text[i + 1] == '\n') { continue; }
                w.paste_text[kept++] = w.paste_text[i];
            }
            w.paste_text[kept] = '\0';
            *length = kept;
            result = w.paste_text;
        }
        GlobalUnlock(memory);
    }
    CloseClipboard();
    return result;
}

// Entry point

// A folder in an environment variable that holds one (APPDATA, LOCALAPPDATA), as UTF-8, then
// the app's name, into path: NULL if the variable isn't set or the path doesn't fit.
static const char* files_folder(char* path, const wchar_t* variable, const char* name)
{
    const wchar_t* base = _wgetenv(variable);
    if (base == NULL || base[0] == L'\0')
    {
        return NULL;
    }
    const int converted = WideCharToMultiByte(CP_UTF8, 0, base, -1, path, DESKTOP_PATH_SIZE, NULL, NULL);
    if (converted <= 0)
    {
        return NULL;
    }
    const size_t length = strlen(path);
    const int added = snprintf(path + length, DESKTOP_PATH_SIZE - length, "\\%s", name);
    return added > 0 && (size_t)added < DESKTOP_PATH_SIZE - length ? path : NULL;
}

// The app's folders (desktop_files_init): <name>_resources\ beside the executable, whose path
// is given as UTF-8 (as build.bat puts every app in one folder), data in the roaming APPDATA,
// the cache in LOCALAPPDATA.
static void files_init(const char* executable, const char* name)
{
    char resources[DESKTOP_PATH_SIZE];
    char data[DESKTOP_PATH_SIZE];
    char cache[DESKTOP_PATH_SIZE];
    const char* resources_path = NULL;
    const char* slash = strrchr(executable, '\\');
    if (slash != NULL)
    {
        const int length = snprintf(resources, DESKTOP_PATH_SIZE, "%.*s\\%s_resources", (int)(slash - executable), executable, name);
        resources_path = length > 0 && length < DESKTOP_PATH_SIZE ? resources : NULL;
    }
    desktop_files_init(resources_path, files_folder(data, L"APPDATA", name), files_folder(cache, L"LOCALAPPDATA", name));
}

int main(int argc, char* argv[])
{
    // The app's name and folders, from its executable's path, as UTF-8 (argv[0] is in the ANSI
    // code page).
    {
        WCHAR path[MAX_PATH];
        char path_utf8[MAX_PATH * 3];
        const DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
        const int converted = length > 0 && length < MAX_PATH ? WideCharToMultiByte(CP_UTF8, 0, path, (int)length, path_utf8, (int)sizeof(path_utf8) - 1, NULL, NULL) : 0;
        path_utf8[converted > 0 ? converted : 0] = '\0';
        desktop_app_name(path_utf8, w.name, sizeof(w.name));
        files_init(path_utf8, w.name);
    }

    // The app is a windowed program (build.bat links it so), as a console program's console
    // opens in front of its window and keeps the focus. Its log (stdout) goes where whatever
    // started it sent its output, a file, say, or else to that program's console, if it has
    // one; started from Explorer, nowhere.
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if ((out == NULL || out == INVALID_HANDLE_VALUE) && AttachConsole(ATTACH_PARENT_PROCESS))
    {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }

    // Window pixels are screen pixels, on every monitor.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    app_config_t config;
    desktop_config_init(&config, w.name, WINDOWS_DEFAULT_WIDTH, WINDOWS_DEFAULT_HEIGHT, WINDOWS_DEFAULT_PIXEL_SIZE);
    app_configure(&config);
    desktop_snapshot_size(&config, argc, (const char* const*)argv);
    w.vsync = config.vsync;
    w.follow = config.resize == APP_RESIZE_FOLLOW;
    w.chosen_pixel_size = config.pixel_size;
    w.refresh_timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (w.refresh_timer == NULL)
    {
        w.refresh_timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    }
    w.present_start = CreateSemaphoreW(NULL, 0, 1, NULL);
    w.present_done = CreateSemaphoreW(NULL, 0, 1, NULL);
    if (w.present_start != NULL && w.present_done != NULL)
    {
        w.present_thread = CreateThread(NULL, 0, &presenter, NULL, 0, NULL);
    }

    sr_display_t* display = create_display(&config);
    if (display == NULL)
    {
        fprintf(stderr, "Can't make the window and display\n");
        return 1;
    }
    {
        const UINT dpi = GetDpiForWindow(w.window);
        char line[128];
        snprintf(line, sizeof(line), "Windows: DPI %u, pixel size %u%s, presenter thread %s\n", (unsigned)dpi, (unsigned)pixel_size_at(dpi), w.chosen_pixel_size == 0 ? " (automatic)" : "", w.present_thread != NULL ? "yes" : "no");
        platform_log(line);
    }
    // argv is in the ANSI code page, as fopen takes its paths.
    desktop_snapshot(display, &config, argc, (const char* const*)argv);
    desktop_trace(argc, (const char* const*)argv);
    app_init(display);
    // The window got the focus as it was shown: the app hears of it now.
    w.started = true;
    if (w.focused)
    {
        desktop_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
    }

    while (!w.quitting)
    {
        pump_messages();
        if (w.quitting)
        {
            break;
        }
        if (w.suspended)
        {
            WaitMessage();
            continue;
        }
        if (w.vsync)
        {
            wait_for_refresh();
        }
        run_frame();
    }

    desktop_loop_end();
    app_cleanup();
    sr_display_destroy(display);
    free(w.paste_text);
    return 0;
}
