// The Linux platform layer for an app (app.h; src/app.cpp is the test app), on Xlib alone
// (and its MIT-SHM and RENDER extensions where the server has them): the entry point and its
// loop, a window that shows the display's frames, and events (app_event): keyboard and mouse
// input, the clipboard, and the window's lifecycle (resized, unmapped, focus, closed). Wayland
// desktops run it through XWayland. The clock and the thread pool are
// platforms/posix/platform_posix.c's.
//
// main() asks the app how it wants its display (app_configure), makes the window and the
// display from that and gives it to the app (app_init), then runs the loop: it hands the app
// the events X has queued, waits (with vsync, until the next tick of a LINUX_REFRESH_HZ timer,
// as X has no vsync for an image put into a window; still waking for events), then has the app
// draw a frame (app_frame).
//
// The display (sr_display_create) sends each frame, or each band of it, into an XImage of
// 32-bit pixels at the backbuffer's size (converted from 565 ones unless the build is
// SR_PIXEL_888), in memory shared with the X server where it can be (MIT-SHM), and once its
// last row is in, puts it in the window. The config's resize mode picks what resizing the
// window does, as on macOS:
// - APP_RESIZE_FIXED: the backbuffer keeps its size and is shown at the largest whole number
//   of screen pixels per pixel that fits the window (or smoothly down, if even 1 doesn't),
//   centred on the window's black background.
// - APP_RESIZE_FOLLOW: the backbuffer takes the window's size divided by the pixel size
//   (sr_display_resize, between frames), shown at the pixel size.
// With the RENDER extension (LINUX_XRENDER) the image is put into a pixmap on the server, and
// composited into the window through a scaling transform, so the server scales it; without it,
// the CPU scales it into a second image the size it is shown at.
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xresource.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XShm.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/select.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "app.h"
#include "platform.h"
#include "config.h"
#include "app_icon.h"
#if LINUX_XRENDER
#include <X11/extensions/Xrender.h>
#endif

// An XImage of 32-bit pixels, in memory shared with the server where it can be.
typedef struct
{
    XImage* image;
    XShmSegmentInfo segment;
    bool shared;                        // in shared memory (segment is in use)
    bool pending;                       // put with a completion event that hasn't arrived
    uint32_t width;                     // its size: the most it can hold
    uint32_t height;
} x_image_t;

static struct
{
    Display* display;
    int screen;
    Visual* visual;
    int depth;
    Window window;
    GC gc;
    Atom wm_protocols;
    Atom wm_delete_window;
    Atom clipboard;
    Atom utf8_string;
    Atom targets;
    Atom selection_property;
    XIM input_method;
    XIC input_context;
    bool shm;                           // the server shares memory (MIT-SHM)
    int completion;                     // the event type a shared put's completion arrives as
    bool swap;                          // the server's byte order isn't this machine's

    // The app's configuration.
    bool vsync;
    bool follow;
    uint32_t pixel_size;

    // The display, and the frame it is sent into.
    sr_display_t* display_sr;
    uint32_t width;                     // the backbuffer's size
    uint32_t height;
    uint32_t target_width;              // the size it should have (APP_RESIZE_FOLLOW), from layout
    uint32_t target_height;
    x_image_t frame;                    // the frame, at the backbuffer's size (or more)
    bool frame_started;                 // part of the frame has been sent into it

    // Where the frame is shown in the window: from layout.
    uint32_t window_width;
    uint32_t window_height;
    double scale;                       // window pixels per backbuffer pixel
    bool clear;                         // paint the window black first (its layout changed, or it was exposed)
    int32_t shown_x;
    int32_t shown_y;
    uint32_t shown_width;
    uint32_t shown_height;

#if LINUX_XRENDER
    bool render;                        // the server has RENDER
    XRenderPictFormat* format;
    Pixmap frame_pixmap;                // the frame on the server, its size the frame image's
    Picture frame_picture;
    Picture window_picture;
    double frame_picture_scale;         // the transform frame_picture has (0: none set yet)
#endif
    x_image_t scaled;                   // without RENDER: the frame as it is shown

    // Input.
    bool keys_down[256];                // by keycode, to tell an auto-repeat
    uint32_t last_button;               // the last mouse button pressed, when and where, for
    Time last_press_time;               // double clicks
    int32_t last_press_x;
    int32_t last_press_y;
    uint32_t clicks;

    // The clipboard: the text this app owns, and the text last got from another.
    char* clipboard_text;
    uint32_t clipboard_length;
    char* paste_text;

    bool suspended;                     // unmapped (minimised): no frames
    bool quitting;                      // the app called platform_quit
} x;

// Converts a row of the backbuffer's pixels to the image's (0x00RRGGBB as 32-bit pixels, the
// visual's masks). 565 channels are widened by repeating their top bits, so white stays white.
static void convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width)
{
    for (uint32_t i = 0; i < width; ++i)
    {
#if defined(SR_PIXEL_888)
        uint32_t p = in[i];
#else
        const uint32_t c = SR_PIXEL_FIX_BYTE_ORDER(in[i]);
        const uint32_t r = (c >> 11) & 0x1f;
        const uint32_t g = (c >> 5) & 0x3f;
        const uint32_t b = c & 0x1f;
        uint32_t p = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#endif
        out[i] = x.swap ? __builtin_bswap32(p) : p;
    }
}

// X errors while trying shared memory (a server that can't reach this machine's, say) are
// caught rather than fatal: the image falls back to unshared memory.
static bool x_error_trapped;

static int x_error_trap_handler(Display* display, XErrorEvent* event)
{
    SR_UNUSED(display);
    SR_UNUSED(event);
    x_error_trapped = true;
    return 0;
}

// Makes an image of 32-bit pixels, shared with the server if it can be.
static bool x_image_create(x_image_t* image, uint32_t width, uint32_t height)
{
    memset(image, 0, sizeof(*image));
    image->width = width;
    image->height = height;
    if (x.shm)
    {
        image->image = XShmCreateImage(x.display, x.visual, (unsigned)x.depth, ZPixmap, NULL, &image->segment, width, height);
        if (image->image != NULL)
        {
            image->segment.shmid = shmget(IPC_PRIVATE, (size_t)image->image->bytes_per_line * height, IPC_CREAT | 0600);
            if (image->segment.shmid >= 0)
            {
                image->segment.shmaddr = image->image->data = shmat(image->segment.shmid, NULL, 0);
                if (image->segment.shmaddr != (char*)-1)
                {
                    image->segment.readOnly = False;
                    x_error_trapped = false;
                    int (*handler)(Display*, XErrorEvent*) = XSetErrorHandler(&x_error_trap_handler);
                    const Status attached = XShmAttach(x.display, &image->segment);
                    XSync(x.display, False);
                    XSetErrorHandler(handler);
                    // Marked for removal now, so it goes when both sides detach, even if the
                    // app ends without detaching.
                    shmctl(image->segment.shmid, IPC_RMID, NULL);
                    if (attached && !x_error_trapped)
                    {
                        image->shared = true;
                        return true;
                    }
                    shmdt(image->segment.shmaddr);
                }
                else
                {
                    shmctl(image->segment.shmid, IPC_RMID, NULL);
                }
            }
            image->image->data = NULL;
            XDestroyImage(image->image);
        }
        // This server can't share memory: don't try again.
        x.shm = false;
        platform_log("MIT-SHM unavailable: using unshared images\n");
    }
    image->image = XCreateImage(x.display, x.visual, (unsigned)x.depth, ZPixmap, 0, NULL, width, height, 32, 0);
    if (image->image == NULL)
    {
        return false;
    }
    image->image->data = malloc((size_t)image->image->bytes_per_line * height);
    return image->image->data != NULL;
}

// Whether an event is the completion of a shared put of an image (arg).
static Bool x_image_completed(Display* display, XEvent* event, XPointer arg)
{
    SR_UNUSED(display);
    const x_image_t* image = (const x_image_t*)arg;
    return event->type == x.completion && ((XShmCompletionEvent*)event)->shmseg == image->segment.shmseg;
}

// Waits until the server has read an image put earlier, before it is written again. Its
// completion may already have been taken off the queue with the other events (handle_event),
// which clears pending.
static void x_image_wait(x_image_t* image)
{
    if (image->pending)
    {
        XEvent event;
        XIfEvent(x.display, &event, &x_image_completed, (XPointer)image);
        image->pending = false;
    }
}

static void x_image_destroy(x_image_t* image)
{
    if (image->image == NULL)
    {
        return;
    }
    x_image_wait(image);
    if (image->shared)
    {
        XShmDetach(x.display, &image->segment);
        XSync(x.display, False);
        shmdt(image->segment.shmaddr);
        image->image->data = NULL;
    }
    XDestroyImage(image->image);
    image->image = NULL;
}

// Puts part of an image into a drawable (the window, or the frame's pixmap).
static void x_image_put(x_image_t* image, Drawable drawable, int32_t x0, int32_t y0, uint32_t width, uint32_t height)
{
    if (image->shared)
    {
        XShmPutImage(x.display, drawable, x.gc, image->image, 0, 0, x0, y0, width, height, True);
        image->pending = true;
    }
    else
    {
        XPutImage(x.display, drawable, x.gc, image->image, 0, 0, x0, y0, width, height);
    }
}

#if LINUX_XRENDER
// The frame's pixmap and picture, the frame image's size.
static void render_frame_create(void)
{
    x.frame_pixmap = XCreatePixmap(x.display, x.window, x.frame.width, x.frame.height, (unsigned)x.depth);
    x.frame_picture = XRenderCreatePicture(x.display, x.frame_pixmap, x.format, 0, NULL);
    x.frame_picture_scale = 0;
}

static void render_frame_destroy(void)
{
    if (x.frame_picture != None) { XRenderFreePicture(x.display, x.frame_picture); }
    if (x.frame_pixmap != None) { XFreePixmap(x.display, x.frame_pixmap); }
    x.frame_picture = None;
    x.frame_pixmap = None;
}
#endif

// Works out where the frame is shown in the window (and with APP_RESIZE_FOLLOW, the size the
// backbuffer should have): on whole pixels, centred.
static void layout(void)
{
    if (x.follow)
    {
        // At least 16 pixels each way, and a pitch that fits an int16_t (see sr_display_resize).
        const uint32_t max = (1u << 15) / sizeof(uint32_t) - 1;
        uint32_t w = x.window_width / x.pixel_size;
        uint32_t h = x.window_height / x.pixel_size;
        x.target_width = w < 16 ? 16 : w > max ? max : w;
        x.target_height = h < 16 ? 16 : h > max ? max : h;
        x.scale = x.pixel_size;
    }
    else
    {
        const double fit_width = (double)x.window_width / x.width;
        const double fit_height = (double)x.window_height / x.height;
        const double fit = fit_width < fit_height ? fit_width : fit_height;
        x.scale = fit >= 1.0 ? (double)(uint32_t)fit : fit;
    }
    x.shown_width = (uint32_t)(x.target_width * x.scale + 0.5);
    x.shown_height = (uint32_t)(x.target_height * x.scale + 0.5);
    if (x.shown_width < 1) { x.shown_width = 1; }
    if (x.shown_height < 1) { x.shown_height = 1; }
    x.shown_x = ((int32_t)x.window_width - (int32_t)x.shown_width) / 2;
    x.shown_y = ((int32_t)x.window_height - (int32_t)x.shown_height) / 2;
    // The bars around the frame: a resized window can keep what was in it (XWayland does).
    x.clear = true;
}

// APP_RESIZE_FOLLOW: gives the display the size layout worked out, if it has changed, between
// frames. The frame image only grows, to the next multiple of 256 pixels each way, so that
// dragging the window's edge only makes a new one now and then.
static void apply_size(void)
{
    if (x.target_width == x.width && x.target_height == x.height)
    {
        return;
    }
    if (!sr_display_resize(x.display_sr, (uint16_t)x.target_width, (uint16_t)x.target_height))
    {
        return;
    }
    x.width = x.target_width;
    x.height = x.target_height;
    if (x.width > x.frame.width || x.height > x.frame.height)
    {
        const uint32_t w = x.width > x.frame.width ? (x.width + 255) & ~255u : x.frame.width;
        const uint32_t h = x.height > x.frame.height ? (x.height + 255) & ~255u : x.frame.height;
        x_image_destroy(&x.frame);
        x_image_create(&x.frame, w, h);
#if LINUX_XRENDER
        if (x.render)
        {
            render_frame_destroy();
            render_frame_create();
        }
#endif
    }
    app_event(&(app_event_t){ .resize = { APP_EVENT_RESIZED, (uint16_t)x.width, (uint16_t)x.height } });
}

// Shows the frame in the window, scaled and centred (see layout).
static void present(void)
{
    if (x.clear)
    {
        XClearWindow(x.display, x.window);
        x.clear = false;
    }
#if LINUX_XRENDER
    if (x.render)
    {
        x_image_put(&x.frame, x.frame_pixmap, 0, 0, x.width, x.height);
        if (x.frame_picture_scale != x.scale)
        {
            // The transform maps the window's pixels to the frame's.
            XTransform transform = { {
                { XDoubleToFixed(1.0 / x.scale), 0, 0 },
                { 0, XDoubleToFixed(1.0 / x.scale), 0 },
                { 0, 0, XDoubleToFixed(1.0) },
            } };
            XRenderSetPictureTransform(x.display, x.frame_picture, &transform);
            XRenderSetPictureFilter(x.display, x.frame_picture, x.scale >= 1.0 ? FilterNearest : FilterBilinear, NULL, 0);
            x.frame_picture_scale = x.scale;
        }
        XRenderComposite(x.display, PictOpSrc, x.frame_picture, None, x.window_picture, 0, 0, 0, 0, x.shown_x, x.shown_y, x.shown_width, x.shown_height);
        XFlush(x.display);
        return;
    }
#endif
    if (x.scale == 1.0)
    {
        x_image_put(&x.frame, x.window, x.shown_x, x.shown_y, x.width, x.height);
        XFlush(x.display);
        return;
    }

    // Scaled on the CPU, nearest, into an image the size it is shown at.
    if (x.scaled.image == NULL || x.shown_width > x.scaled.width || x.shown_height > x.scaled.height)
    {
        x_image_destroy(&x.scaled);
        x_image_create(&x.scaled, x.shown_width, x.shown_height);
    }
    x_image_wait(&x.scaled);
    const uint32_t* src = (const uint32_t*)x.frame.image->data;
    const uint32_t src_stride = (uint32_t)x.frame.image->bytes_per_line / sizeof(uint32_t);
    const uint32_t dst_stride = (uint32_t)x.scaled.image->bytes_per_line / sizeof(uint32_t);
    uint32_t* dst = (uint32_t*)x.scaled.image->data;
    for (uint32_t dy = 0; dy < x.shown_height; ++dy)
    {
        uint32_t sy = (uint32_t)(dy / x.scale);
        if (sy >= x.height) { sy = x.height - 1; }
        const uint32_t* s = src + (size_t)src_stride * sy;
        uint32_t* d = dst + (size_t)dst_stride * dy;
        if (dy > 0 && (uint32_t)((dy - 1) / x.scale) == sy)
        {
            memcpy(d, d - dst_stride, x.shown_width * sizeof(uint32_t));
            continue;
        }
        for (uint32_t dx = 0; dx < x.shown_width; ++dx)
        {
            uint32_t sx = (uint32_t)(dx / x.scale);
            d[dx] = s[sx < x.width ? sx : x.width - 1];
        }
    }
    x_image_put(&x.scaled, x.window, x.shown_x, x.shown_y, x.shown_width, x.shown_height);
    XFlush(x.display);
}

// The display

static void display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x0, int16_t y0, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    if (!x.frame_started)
    {
        // The server may still be reading the last frame out of shared memory.
        x_image_wait(&x.frame);
        x.frame_started = true;
    }
    uint8_t* base = (uint8_t*)x.frame.image->data;
    const size_t stride = (size_t)x.frame.image->bytes_per_line;
    for (int32_t row = 0; row < h; ++row)
    {
        convert_row((uint32_t*)(base + stride * (uint32_t)(y0 + row)) + x0, (const sr_pixel_t*)((const uint8_t*)pixels + (size_t)pitch * (uint32_t)row), w);
    }
    if (y0 + h < (int32_t)x.height)
    {
        return;
    }
    present();
    x.frame_started = false;
}

static void display_destroy(sr_display_t* display)
{
    SR_UNUSED(display);
#if LINUX_XRENDER
    if (x.render)
    {
        render_frame_destroy();
        XRenderFreePicture(x.display, x.window_picture);
    }
#endif
    x_image_destroy(&x.scaled);
    x_image_destroy(&x.frame);
    XDestroyWindow(x.display, x.window);
    x.display_sr = NULL;
}

// Makes the window and the display, from the app's config.
static sr_display_t* create_display(const app_config_t* config)
{
    uint32_t width = config->width;
    uint32_t height = config->height;
    if (config->rotation == sr_display_rotation_90 || config->rotation == sr_display_rotation_270)
    {
        const uint32_t w = width;
        width = height;
        height = w;
    }
    x.width = x.target_width = width;
    x.height = x.target_height = height;

    // The window at the pixel size, or at the largest that fits on the screen.
    const uint32_t screen_width = (uint32_t)DisplayWidth(x.display, x.screen);
    const uint32_t screen_height = (uint32_t)DisplayHeight(x.display, x.screen);
    uint32_t size = x.pixel_size;
    while (size > 1 && (width * size > screen_width || height * size > screen_height)) { --size; }
    x.window_width = width * size;
    x.window_height = height * size;
    if (x.window_width > screen_width || x.window_height > screen_height)
    {
        const double fit_width = (double)screen_width / width;
        const double fit_height = (double)screen_height / height;
        const double fit = (fit_width < fit_height ? fit_width : fit_height) * 0.9;
        x.window_width = (uint32_t)(width * fit);
        x.window_height = (uint32_t)(height * fit);
    }

    XSetWindowAttributes attributes;
    attributes.background_pixel = BlackPixel(x.display, x.screen);
    attributes.bit_gravity = ForgetGravity;
    attributes.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | FocusChangeMask;
    x.window = XCreateWindow(x.display, RootWindow(x.display, x.screen), 0, 0, x.window_width, x.window_height, 0, x.depth, InputOutput, x.visual, CWBackPixel | CWBitGravity | CWEventMask, &attributes);
    x.gc = XCreateGC(x.display, x.window, 0, NULL);

    // Its title, its close button, and how small it can be: half a screen pixel per backbuffer
    // pixel, or with APP_RESIZE_FOLLOW, 160x120.
    XStoreName(x.display, x.window, config->title);
    XChangeProperty(x.display, x.window, XInternAtom(x.display, "_NET_WM_NAME", False), x.utf8_string, 8, PropModeReplace, (const unsigned char*)config->title, (int)strlen(config->title));
    XSetWMProtocols(x.display, x.window, &x.wm_delete_window, 1);
    XSizeHints* hints = XAllocSizeHints();
    hints->flags = PMinSize;
    hints->min_width = x.follow ? 160 : (int)((width + 1) / 2);
    hints->min_height = x.follow ? 120 : (int)((height + 1) / 2);
    XSetWMNormalHints(x.display, x.window, hints);
    XFree(hints);
    XClassHint* class_hint = XAllocClassHint();
    class_hint->res_name = (char*)config->title;
    class_hint->res_class = (char*)config->title;
    XSetClassHint(x.display, x.window, class_hint);
    XFree(class_hint);

    // Its icon (app_icon.h: the macOS app's), for the title bar, Alt-Tab and the overview.
    // Xlib takes a 32-bit property as an array of longs, 64-bit here, so it is copied into one.
    const uint32_t icon_count = (uint32_t)(sizeof(app_icon) / sizeof(app_icon[0]));
    unsigned long* icon = (unsigned long*)malloc(sizeof(unsigned long) * icon_count);
    if (icon != NULL)
    {
        for (uint32_t i = 0; i < icon_count; ++i) { icon[i] = app_icon[i]; }
        XChangeProperty(x.display, x.window, XInternAtom(x.display, "_NET_WM_ICON", False), XA_CARDINAL, 32, PropModeReplace, (const unsigned char*)icon, (int)icon_count);
        free(icon);
    }

    // Typed text, composed by the input method (UTF-8); without one, keys' Latin-1 characters.
    x.input_method = XOpenIM(x.display, NULL, NULL, NULL);
    if (x.input_method != NULL)
    {
        x.input_context = XCreateIC(x.input_method, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, x.window, XNFocusWindow, x.window, NULL);
    }

    if (!x_image_create(&x.frame, width, height))
    {
        return NULL;
    }
#if LINUX_XRENDER
    if (x.render)
    {
        x.window_picture = XRenderCreatePicture(x.display, x.window, x.format, 0, NULL);
        render_frame_create();
    }
#endif
    layout();

    XMapWindow(x.display, x.window);
    XFlush(x.display);

    sr_display_t* display = sr_display_create((uint16_t)width, (uint16_t)height, config->band_rows, config->allocator, &display_destroy, &display_send, NULL, config->allocator);
    if (display == NULL)
    {
        return NULL;
    }
    display->rotation = config->rotation;
    x.display_sr = display;
    return display;
}

// Events

// The app_key_t of a key, or -1: by its unshifted keysym, except for the digits of the main
// keyboard's number row, which go by where they are (the keycode: evdev's, plus 8), as what
// the layout puts on them varies (AZERTY's are shifted).
static int32_t key_app_key(const XKeyEvent* event)
{
    if (event->keycode >= 10 && event->keycode <= 19)
    {
        return event->keycode == 19 ? APP_KEY_0 : APP_KEY_0 + (int32_t)(event->keycode - 9);
    }
    const KeySym keysym = XLookupKeysym((XKeyEvent*)event, 0);
    switch (keysym)
    {
    case XK_Shift_L: case XK_Shift_R: return APP_KEY_SHIFT;
    case XK_Control_L: case XK_Control_R: return APP_KEY_CONTROL;
    case XK_Alt_L: case XK_Alt_R: case XK_Meta_L: case XK_Meta_R: case XK_ISO_Level3_Shift: return APP_KEY_ALT;
    case XK_Escape: return APP_KEY_ESCAPE;
    case XK_Return: case XK_KP_Enter: return APP_KEY_ENTER;
    case XK_Tab: case XK_ISO_Left_Tab: return APP_KEY_TAB;
    case XK_BackSpace: return APP_KEY_BACKSPACE;
    case XK_Delete: case XK_KP_Delete: return APP_KEY_DELETE;
    case XK_space: return APP_KEY_SPACE;
    case XK_Left: case XK_KP_Left: return APP_KEY_LEFT;
    case XK_Right: case XK_KP_Right: return APP_KEY_RIGHT;
    case XK_Up: case XK_KP_Up: return APP_KEY_UP;
    case XK_Down: case XK_KP_Down: return APP_KEY_DOWN;
    case XK_Home: case XK_KP_Home: return APP_KEY_HOME;
    case XK_End: case XK_KP_End: return APP_KEY_END;
    case XK_Page_Up: case XK_KP_Page_Up: return APP_KEY_PAGE_UP;
    case XK_Page_Down: case XK_KP_Page_Down: return APP_KEY_PAGE_DOWN;
    default:
        if (keysym >= XK_a && keysym <= XK_z) { return APP_KEY_A + (int32_t)(keysym - XK_a); }
        if (keysym >= XK_F1 && keysym <= XK_F12) { return APP_KEY_F1 + (int32_t)(keysym - XK_F1); }
        return -1;
    }
}

// Sends what a key press types (unless it's a shortcut: Ctrl held), as code points.
static void key_text(XKeyEvent* event)
{
    if ((event->state & ControlMask) != 0)
    {
        return;
    }
    char text[64];
    int length;
    if (x.input_context != NULL)
    {
        Status status;
        length = Xutf8LookupString(x.input_context, event, text, (int)sizeof(text), NULL, &status);
        if (status != XLookupChars && status != XLookupBoth) { return; }
    }
    else
    {
        length = XLookupString(event, text, (int)sizeof(text), NULL, NULL);
    }
    for (int i = 0; i < length;)
    {
        uint32_t c = (uint8_t)text[i++];
        if (x.input_context != NULL && c >= 0x80)
        {
            // UTF-8: the lead byte says how many continuation bytes follow.
            const int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
            c &= more == 3 ? 0x07u : more == 2 ? 0x0fu : 0x1fu;
            for (int k = 0; k < more && i < length; ++k) { c = (c << 6) | ((uint8_t)text[i++] & 0x3fu); }
        }
        if (c >= 0x20 && c != 0x7f)
        {
            app_event(&(app_event_t){ .text = { APP_EVENT_TEXT, c } });
        }
    }
}

// Where a point in the window falls in the backbuffer (see layout).
static int32_t window_to_backbuffer(int32_t v, int32_t shown)
{
    // Rounded down, also left of or above the picture, where it's negative.
    const double d = (v - shown) / x.scale;
    const int32_t i = (int32_t)d;
    return d < (double)i ? i - 1 : i;
}

// Hands another client the clipboard's text, as UTF-8, or the targets it comes as.
static void clipboard_request(const XSelectionRequestEvent* request)
{
    XSelectionEvent reply;
    memset(&reply, 0, sizeof(reply));
    reply.type = SelectionNotify;
    reply.requestor = request->requestor;
    reply.selection = request->selection;
    reply.target = request->target;
    reply.time = request->time;
    reply.property = None;
    if (request->target == x.targets)
    {
        const Atom targets[] = { x.targets, x.utf8_string, XA_STRING };
        XChangeProperty(x.display, request->requestor, request->property, XA_ATOM, 32, PropModeReplace, (const unsigned char*)targets, 3);
        reply.property = request->property;
    }
    else if ((request->target == x.utf8_string || request->target == XA_STRING) && x.clipboard_text != NULL)
    {
        XChangeProperty(x.display, request->requestor, request->property, request->target, 8, PropModeReplace, (const unsigned char*)x.clipboard_text, (int)x.clipboard_length);
        reply.property = request->property;
    }
    XSendEvent(x.display, request->requestor, False, 0, (XEvent*)&reply);
}

static void set_suspended(bool hidden)
{
    if (hidden == x.suspended) { return; }
    x.suspended = hidden;
    app_event(&(app_event_t){ .type = hidden ? APP_EVENT_SUSPENDED : APP_EVENT_RESUMED });
}

// Hands the app one X event.
static void handle_event(XEvent* event)
{
    if (event->type == x.completion)
    {
        // The server has read an image put in shared memory: it can be written again.
        if (x_image_completed(x.display, event, (XPointer)&x.frame)) { x.frame.pending = false; }
        if (x_image_completed(x.display, event, (XPointer)&x.scaled)) { x.scaled.pending = false; }
        return;
    }
    if (XFilterEvent(event, None))
    {
        return;                         // the input method's
    }
    switch (event->type)
    {
    case KeyPress:
    case KeyRelease:
    {
        const bool down = event->type == KeyPress;
        const uint32_t code = event->xkey.keycode & 0xffu;
        const bool repeat = down && x.keys_down[code];
        x.keys_down[code] = down;
        const int32_t key = key_app_key(&event->xkey);
        if (key >= 0)
        {
            app_event(&(app_event_t){ .key = { down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, (app_key_t)key, repeat } });
        }
        if (down)
        {
            key_text(&event->xkey);
        }
        break;
    }
    case ButtonPress:
    case ButtonRelease:
    {
        const XButtonEvent* b = &event->xbutton;
        const bool down = event->type == ButtonPress;
        if (b->button >= 4 && b->button <= 7)
        {
            // The wheel: a press per notch (4 and 5 up and down, 6 and 7 left and right).
            if (down)
            {
                const float dx = b->button == 6 ? -1.0f : b->button == 7 ? 1.0f : 0.0f;
                const float dy = b->button == 4 ? 1.0f : b->button == 5 ? -1.0f : 0.0f;
                app_event(&(app_event_t){ .scroll = { APP_EVENT_SCROLL, dx, dy } });
            }
            break;
        }
        const app_mouse_button_t button = b->button == 1 ? APP_MOUSE_LEFT : b->button == 2 ? APP_MOUSE_MIDDLE : APP_MOUSE_RIGHT;
        if (b->button > 3) { break; }
        if (down)
        {
            // X has no click counts: a press soon after the last, near it, is the next click.
            const bool again = b->button == x.last_button && b->time - x.last_press_time < 400 && abs(b->x - x.last_press_x) < 4 && abs(b->y - x.last_press_y) < 4;
            x.clicks = again ? x.clicks + 1 : 1;
            x.last_button = b->button;
            x.last_press_time = b->time;
            x.last_press_x = b->x;
            x.last_press_y = b->y;
        }
        app_event(&(app_event_t){ .mouse_button = { down ? APP_EVENT_MOUSE_DOWN : APP_EVENT_MOUSE_UP, window_to_backbuffer(b->x, x.shown_x), window_to_backbuffer(b->y, x.shown_y), button, x.clicks } });
        break;
    }
    case MotionNotify:
        app_event(&(app_event_t){ .mouse_move = { APP_EVENT_MOUSE_MOVE, window_to_backbuffer(event->xmotion.x, x.shown_x), window_to_backbuffer(event->xmotion.y, x.shown_y) } });
        break;
    case ConfigureNotify:
        if ((uint32_t)event->xconfigure.width != x.window_width || (uint32_t)event->xconfigure.height != x.window_height)
        {
            x.window_width = (uint32_t)event->xconfigure.width;
            x.window_height = (uint32_t)event->xconfigure.height;
            layout();
        }
        break;
    case Expose: x.clear = true; break;
    case UnmapNotify: set_suspended(true); break;
    case MapNotify: set_suspended(false); break;
    case FocusIn:
        if (x.input_context != NULL) { XSetICFocus(x.input_context); }
        app_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
        break;
    case FocusOut:
        if (x.input_context != NULL) { XUnsetICFocus(x.input_context); }
        // Keys down now won't report going up here: the app lets go of them, and so does this.
        memset(x.keys_down, 0, sizeof(x.keys_down));
        app_event(&(app_event_t){ .type = APP_EVENT_UNFOCUSED });
        break;
    case ClientMessage:
        if (event->xclient.message_type == x.wm_protocols && (Atom)event->xclient.data.l[0] == x.wm_delete_window)
        {
            app_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
        }
        break;
    case SelectionRequest:
        clipboard_request(&event->xselectionrequest);
        break;
    case SelectionClear:
        free(x.clipboard_text);
        x.clipboard_text = NULL;
        x.clipboard_length = 0;
        break;
    default:
        break;
    }
}

// Hands the app the events X has queued.
static void pump_events(void)
{
    while (XPending(x.display) > 0)
    {
        XEvent event;
        XNextEvent(x.display, &event);
        handle_event(&event);
    }
}

// Waits for an X event, or until a time (platform_micros64's; 0 for no limit).
static void wait_for_events(uint64_t until)
{
    XFlush(x.display);
    if (XPending(x.display) > 0)
    {
        return;
    }
    const int fd = ConnectionNumber(x.display);
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    if (until == 0)
    {
        select(fd + 1, &fds, NULL, NULL, NULL);
        return;
    }
    const uint64_t now = platform_micros64();
    if (now >= until)
    {
        return;
    }
    struct timeval timeout = { (time_t)((until - now) / 1000000u), (suseconds_t)((until - now) % 1000000u) };
    select(fd + 1, &fds, NULL, NULL, &timeout);
}

// Platform

void platform_log(const char* text)
{
    fputs(text, stdout);
    fflush(stdout);
}

void platform_screen(platform_screen_t* screen)
{
    screen->scale = (float)x.scale;
    screen->inset_left = 0;
    screen->inset_top = 0;
    screen->inset_right = 0;
    screen->inset_bottom = 0;
    screen->rotation = x.display_sr != NULL ? x.display_sr->rotation : sr_display_rotation_0;
}

void platform_quit(void)
{
    x.quitting = true;
}

void platform_clipboard_set(const char* text, uint32_t length)
{
    char* copy = (char*)malloc(length + 1);
    if (copy == NULL) { return; }
    memcpy(copy, text, length);
    copy[length] = '\0';
    free(x.clipboard_text);
    x.clipboard_text = copy;
    x.clipboard_length = length;
    XSetSelectionOwner(x.display, x.clipboard, x.window, CurrentTime);
}

static Bool selection_notified(Display* display, XEvent* event, XPointer arg)
{
    SR_UNUSED(display);
    SR_UNUSED(arg);
    return event->type == SelectionNotify && event->xselection.requestor == x.window;
}

// The text stays the platform's until the next call.
const char* platform_clipboard_get(uint32_t* length)
{
    *length = 0;
    if (XGetSelectionOwner(x.display, x.clipboard) == x.window)
    {
        *length = x.clipboard_length;
        return x.clipboard_text;
    }
    // Ask the owner for it as UTF-8, and wait for its answer a quarter of a second at most.
    XConvertSelection(x.display, x.clipboard, x.utf8_string, x.selection_property, x.window, CurrentTime);
    XFlush(x.display);
    XEvent event;
    const uint64_t until = platform_micros64() + 250000u;
    bool answered = false;
    while (!(answered = XCheckIfEvent(x.display, &event, &selection_notified, NULL)) && platform_micros64() < until)
    {
        wait_for_events(until);
    }
    if (!answered || event.xselection.property == None)
    {
        return NULL;
    }
    Atom type;
    int format;
    unsigned long count, remaining;
    unsigned char* data = NULL;
    XGetWindowProperty(x.display, x.window, x.selection_property, 0, 1 << 20, True, AnyPropertyType, &type, &format, &count, &remaining, &data);
    if (data == NULL || format != 8)
    {
        if (data != NULL) { XFree(data); }
        return NULL;
    }
    free(x.paste_text);
    x.paste_text = (char*)malloc(count + 1);
    if (x.paste_text != NULL)
    {
        memcpy(x.paste_text, data, count);
        x.paste_text[count] = '\0';
        *length = (uint32_t)count;
    }
    XFree(data);
    return x.paste_text;
}

// Entry point

// The desktop's scale, as the screen pixels per logical pixel its Xft.dpi says (96 a pixel,
// 192 at 200%), rounded to a whole number; 1 if X doesn't say.
static uint32_t desktop_scale(void)
{
    const char* resources = XResourceManagerString(x.display);
    if (resources == NULL)
    {
        return 1;
    }
    uint32_t scale = 1;
    XrmInitialize();
    XrmDatabase database = XrmGetStringDatabase(resources);
    char* type = NULL;
    XrmValue value;
    if (database != NULL && XrmGetResource(database, "Xft.dpi", "Xft.Dpi", &type, &value) && value.addr != NULL)
    {
        const double dpi = atof(value.addr);
        if (dpi >= 96.0) { scale = (uint32_t)(dpi / 96.0 + 0.5); }
    }
    if (database != NULL) { XrmDestroyDatabase(database); }
    return scale;
}

// The display's allocator unless the app gives one.
static void* default_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void default_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

int main(int argc, char* argv[])
{
    SR_UNUSED(argc);
    SR_UNUSED(argv);

    // For the input method's UTF-8.
    setlocale(LC_CTYPE, "");
    XSetLocaleModifiers("");

    x.display = XOpenDisplay(NULL);
    if (x.display == NULL)
    {
        fprintf(stderr, "Can't open the X display (is DISPLAY set?)\n");
        return 1;
    }
    x.screen = DefaultScreen(x.display);
    x.visual = DefaultVisual(x.display, x.screen);
    x.depth = DefaultDepth(x.display, x.screen);
    if (x.visual->class != TrueColor || x.depth < 24 || x.visual->red_mask != 0xff0000 || x.visual->green_mask != 0xff00 || x.visual->blue_mask != 0xff)
    {
        fprintf(stderr, "The screen's visual isn't 24-bit TrueColor (0xff0000, 0xff00, 0xff)\n");
        return 1;
    }
    // Pixels are written as this machine's 32-bit words: swapped if the server's order differs.
    const uint32_t one = 1;
    x.swap = (ImageByteOrder(x.display) == LSBFirst) != (*(const uint8_t*)&one == 1);
    x.shm = XShmQueryExtension(x.display);
    x.completion = XShmGetEventBase(x.display) + ShmCompletion;
#if LINUX_XRENDER
    int render_event, render_error;
    x.render = XRenderQueryExtension(x.display, &render_event, &render_error);
    if (x.render)
    {
        x.format = XRenderFindVisualFormat(x.display, x.visual);
        x.render = x.format != NULL;
    }
#endif
    x.wm_protocols = XInternAtom(x.display, "WM_PROTOCOLS", False);
    x.wm_delete_window = XInternAtom(x.display, "WM_DELETE_WINDOW", False);
    x.clipboard = XInternAtom(x.display, "CLIPBOARD", False);
    x.utf8_string = XInternAtom(x.display, "UTF8_STRING", False);
    x.targets = XInternAtom(x.display, "TARGETS", False);
    x.selection_property = XInternAtom(x.display, "SR_BACKBUFFER_SELECTION", False);
    // Auto-repeat as presses alone, not releases and presses.
    Bool detectable;
    XkbSetDetectableAutoRepeat(x.display, True, &detectable);

    app_config_t config;
    config.title = "backbuffer";
    config.width = LINUX_DEFAULT_WIDTH;
    config.height = LINUX_DEFAULT_HEIGHT;
    config.rotation = sr_display_rotation_0;
    config.band_rows = 0;
    config.pixel_size = LINUX_DEFAULT_PIXEL_SIZE != 0 ? LINUX_DEFAULT_PIXEL_SIZE : desktop_scale();
    config.resize = APP_RESIZE_FIXED;
    config.vsync = true;
    config.allocator = (sr_allocator_t){ .data = { .ptr = NULL }, .allocate = &default_allocate, .free = &default_free };
    app_configure(&config);
    if (config.pixel_size < 1) { config.pixel_size = 1; }
    x.vsync = config.vsync;
    x.follow = config.resize == APP_RESIZE_FOLLOW;
    x.pixel_size = config.pixel_size;

    sr_display_t* display = create_display(&config);
    if (display == NULL)
    {
        fprintf(stderr, "Can't make the window and display\n");
        return 1;
    }
    {
        char line[128];
        snprintf(line, sizeof(line), "X: MIT-SHM %s, RENDER %s, desktop scale %u, pixel size %u\n", x.shm ? "yes" : "no",
#if LINUX_XRENDER
                 x.render ? "yes" : "no (not on the server)"
#else
                 "no (built without it)"
#endif
                 , (unsigned)desktop_scale(), (unsigned)x.pixel_size);
        platform_log(line);
    }
    app_init(display);

    const uint64_t period = 1000000u / LINUX_REFRESH_HZ;
    uint64_t next = platform_micros64();
    while (!x.quitting)
    {
        pump_events();
        if (x.quitting)
        {
            break;
        }
        if (x.suspended)
        {
            wait_for_events(0);
            next = platform_micros64();
            continue;
        }
        if (x.vsync)
        {
            // Until the next tick, handing the app events as they come.
            while (!x.quitting && platform_micros64() < next)
            {
                wait_for_events(next);
                pump_events();
            }
            next += period;
            const uint64_t now = platform_micros64();
            if (next < now) { next = now + period; }
            if (x.quitting || x.suspended) { continue; }
        }
        if (x.follow)
        {
            apply_size();
        }
        app_frame();
    }

    app_cleanup();
    sr_display_destroy(display);
    if (x.input_context != NULL) { XDestroyIC(x.input_context); }
    if (x.input_method != NULL) { XCloseIM(x.input_method); }
    XFreeGC(x.display, x.gc);
    free(x.clipboard_text);
    free(x.paste_text);
    XCloseDisplay(x.display);
    return 0;
}
