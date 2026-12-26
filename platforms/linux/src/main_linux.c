// The Linux platform layer for an app (app.h; apps/demo/app.c is the test app), on Xlib alone
// (and its MIT-SHM, RENDER and XInput extensions where the server has them): the entry point
// and its loop, a window that shows the display's frames, and events (app_event): keyboard and
// mouse input, a trackpad's pinch (XInput 2.4's gestures, LINUX_XINPUT), the clipboard, the
// power (sysfs's power supplies) and the window's lifecycle (resized, unmapped, focus, closed);
// keeping the screen on (X's screen saver, and the desktop's through D-Bus where libdbus is).
// Wayland desktops run it through XWayland. The clock and the thread pool are
// platforms/posix/platform_posix.c's.
//
// main() asks the app how it wants its display (app_configure), makes the window and the
// display from that and gives it to the app (app_init), then runs the loop: it hands the app
// the events X has queued, then has the app draw a frame (app_frame). With vsync, where the
// server has the Present extension (LINUX_PRESENT), the presenter shows each frame at the
// display's next vblank and the next frame's present waits for it, which paces the app to the
// display. Without Present, an image put into a window has no vsync, so the loop waits for the
// next tick of a LINUX_REFRESH_HZ timer before each frame, still waking for events.
//
// The display (sr_display_create) sends each frame, or each band of it, into an XImage of
// 32-bit pixels at the backbuffer's size (converted from 565 ones on the platform's threads,
// desktop_convert, unless the build is SR_PIXEL_XRGB8888), in memory shared with the X server where it can be (MIT-SHM). Once its
// last row is in, the presenter, a thread with a connection to the server of its own, puts it
// in the window and waits until the server has read it, while the app draws the next frame
// into the other of two images. The next frame's present waits for the presenter. Only the
// presenter's connection touches the images, the pixmap and pictures, and the app's thread does
// only while the presenter is idle (a resize, the end). With MIT-SHM the server already reads
// the image on its own time, so on the Debian machine this took only 1.5% off frames with vsync
// off (about 1 ms each, where XWayland showing them is what limits the rate). The config's
// resize mode picks what resizing the window does, as on macOS:
// - APP_RESIZE_FIXED: the backbuffer keeps its size and is shown at the largest whole number
//   of screen pixels per pixel that fits the window (or smoothly down, if even 1 doesn't),
//   centred on the window's black background.
// - APP_RESIZE_FOLLOW: the backbuffer takes the window's size divided by the pixel size
//   (sr_display_resize, between frames), shown at the pixel size.
// The pixel size is the config's, then Ctrl-0 to 4's (set_pixel_size), as macOS's View menu: 0,
// automatic, is the desktop's scale, which X gives once for all its monitors.
// With the RENDER extension (LINUX_XRENDER) the image is put into a pixmap on the server, and
// composited into the window through a scaling transform, so the server scales it; without it,
// the CPU scales it into a second image the size it is shown at. On the Debian machine a present
// of 1280x720 shown at 0.72x took 551 us with RENDER against 851 us on the CPU, and 480x270 at
// 2x 168 against 367 us.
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
#include <dirent.h>
#include <dlfcn.h>
#include <locale.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "app.h"
#include "platform.h"
#include "platform_desktop.h"
#include "config.h"
#include "app_icon.h"
#if LINUX_XRENDER
#include <X11/extensions/Xrender.h>
#endif
#if LINUX_XINPUT
#include <X11/extensions/XInput2.h>
#ifndef XI_GesturePinchBegin
// Headers from before XInput 2.4 (libxi-dev before 1.8) have no gestures.
#undef LINUX_XINPUT
#define LINUX_XINPUT 0
#endif
#endif
#if LINUX_PRESENT
// Present's protocol and Xlib's macros for an extension's requests: the few requests and the
// event this needs are sent and read here (present_*), so it needs no library beyond Xlib.
#include <X11/Xlibint.h>
#include <X11/extensions/presentproto.h>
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

// What the presenter shows: a frame image's first width by height pixels, where layout says,
// in a window of this size.
typedef struct
{
    x_image_t* frame;
    desktop_layout_t layout;
    uint32_t width;
    uint32_t height;
    uint32_t window_width;
    uint32_t window_height;
    bool clear;                         // paint the bars around the frame black first
} present_job_t;

static struct
{
    Display* display;                   // the app's thread's connection: the window, events, the clipboard
    int screen;
    Visual* visual;
    int depth;
    Window window;
    Atom wm_protocols;
    Atom wm_delete_window;
    Atom wm_state;                      // _NET_WM_STATE, and the states in it that fill the screen
    Atom wm_state_maximized_horz;
    Atom wm_state_maximized_vert;
    Atom wm_state_fullscreen;
    Atom clipboard;
    Atom utf8_string;
    Atom targets;
    Atom selection_property;
    XIM input_method;
    XIC input_context;
    bool swap;                          // the server's byte order isn't this machine's

    // The presenter: its connection, and what the images below are made on.
    Display* present_display;
    Visual* present_visual;
    GC present_gc;
    bool shm;                           // the server shares memory (MIT-SHM)
    int completion;                     // the event type a shared put's completion arrives as
    pthread_t present_thread;
    bool present_threaded;              // the thread runs: without it, frames are presented on the app's
    sem_t present_start;
    sem_t present_done;
    present_job_t present_job;
    bool presenting;                    // a job has been started and not waited for

    // The app's name (desktop_app_name) and configuration.
    char name[256];
    bool vsync;
    bool follow;
    uint32_t chosen_pixel_size;         // the config's or the keys', 0 for automatic: see pixel_size
    float desktop_scale;                // from desktop_scale, at the start

    // The display, and the frame it is sent into.
    sr_display_t* display_sr;
    uint32_t width;                     // the backbuffer's size
    uint32_t height;
    x_image_t frames[2];                // the frames, at the backbuffer's size (or more): one sent into while the other is shown
    uint32_t frame_next;                // the one the next frame is sent into
    bool shown;                         // the other holds a frame presented (present_again)

    // Where the frame is shown in the window.
    uint32_t window_width;
    uint32_t window_height;
    desktop_layout_t layout;            // from layout
    bool clear;                         // paint the window black first (its layout changed, or it was exposed)
    bool fills_screen;                  // maximised or full screen: the pixel size scales the frame within it

#if LINUX_XRENDER
    bool render;                        // the server has RENDER
    XRenderPictFormat* format;
    Pixmap frame_pixmap;                // the frame on the server, its size the frame image's
    Picture frame_picture;
    Picture window_picture;
    float frame_picture_scale;          // the transform frame_picture has (0: none set yet)
#endif
    x_image_t scaled;                   // without RENDER: the frame as it is shown

#if LINUX_PRESENT
    // Vsync with Present: the frame is drawn as it is shown into a pixmap, which PresentPixmap
    // copies into the window at the next vblank.
    int present_opcode;                 // the extension's major opcode
    bool present_vsync;                 // vsync, and the server has Present: frames are shown with it
    Pixmap shown_pixmap;                // the frame as it is shown, its size exactly
    uint32_t shown_width;
    uint32_t shown_height;
#if LINUX_XRENDER
    Picture shown_picture;
#endif
    uint32_t present_serial;            // the last PresentPixmap's
    uint32_t shown_serial;              // the last PresentPixmap's that completed
#endif

    // Input.
    bool keys_down[256];                // by keycode, to tell an auto-repeat
    desktop_clicks_t clicks;            // X has no click counts
#if LINUX_XINPUT
    int xinput_opcode;                  // XInput's major opcode, 0 if the server has no gestures
    double pinch_scale;                 // the pinch's scale at its last event, from 1 at its start
#endif

    // The clipboard: the text this app owns, and the text last got from another.
    char* clipboard_text;
    uint32_t clipboard_length;
    char* paste_text;

    bool suspended;                     // unmapped (minimised): no frames
    bool quitting;                      // the app called platform_quit
    bool screen_kept_on;                // platform_keep_screen_on's
    uint64_t screen_saver_reset_us;     // when the loop last reset the screen saver (desktop_clock_us)
} x;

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
        image->image = XShmCreateImage(x.present_display, x.present_visual, (unsigned)x.depth, ZPixmap, NULL, &image->segment, width, height);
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
                    const Status attached = XShmAttach(x.present_display, &image->segment);
                    XSync(x.present_display, False);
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
    image->image = XCreateImage(x.present_display, x.present_visual, (unsigned)x.depth, ZPixmap, 0, NULL, width, height, 32, 0);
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

// Waits until the server has read an image put earlier, before it is written again. The
// presenter's connection selects no events, so a completion is all that arrives on it.
static void x_image_wait(x_image_t* image)
{
    if (image->pending)
    {
        XEvent event;
        XIfEvent(x.present_display, &event, &x_image_completed, (XPointer)image);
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
        XShmDetach(x.present_display, &image->segment);
        XSync(x.present_display, False);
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
        XShmPutImage(x.present_display, drawable, x.present_gc, image->image, 0, 0, x0, y0, width, height, True);
        image->pending = true;
    }
    else
    {
        XPutImage(x.present_display, drawable, x.present_gc, image->image, 0, 0, x0, y0, width, height);
    }
}

#if LINUX_XRENDER
// The frame's pixmap and picture, the frame images' size.
static void render_frame_create(void)
{
    x.frame_pixmap = XCreatePixmap(x.present_display, x.window, x.frames[0].width, x.frames[0].height, (unsigned)x.depth);
    x.frame_picture = XRenderCreatePicture(x.present_display, x.frame_pixmap, x.format, 0, NULL);
    x.frame_picture_scale = 0;
}

static void render_frame_destroy(void)
{
    if (x.frame_picture != None) { XRenderFreePicture(x.present_display, x.frame_picture); }
    if (x.frame_pixmap != None) { XFreePixmap(x.present_display, x.frame_pixmap); }
    x.frame_picture = None;
    x.frame_pixmap = None;
}
#endif

// How many screen pixels across each backbuffer pixel takes.
static uint32_t pixel_size(void)
{
    return desktop_pixel_size(x.chosen_pixel_size, x.desktop_scale);
}

// Works out where the frame is shown in the window (and with APP_RESIZE_FOLLOW, the size the
// backbuffer should have): with APP_RESIZE_FIXED, at no more than the pixel size while the
// window fills the screen.
static void layout(void)
{
    desktop_layout(&x.layout, x.window_width, x.window_height, x.width, x.height, pixel_size(), x.follow, x.fills_screen ? pixel_size() : 0);
    // The bars around the frame: a resized window can keep what was in it (XWayland does).
    x.clear = true;
}

#if LINUX_PRESENT
// Present, on the presenter's connection. Its events are generic events, which Xlib keeps only
// for an extension that has a handler: this one keeps their type, and notes the serial of each
// PresentPixmap that completes.
static Bool present_wire_to_cookie(Display* dpy, XGenericEventCookie* cookie, xEvent* wire)
{
    const xGenericEvent* event = (const xGenericEvent*)wire;
    cookie->type = event->type & 0x7f;
    cookie->serial = _XSetLastRequestRead(dpy, (xGenericReply*)wire);
    cookie->send_event = (event->type & 0x80) != 0;
    cookie->display = dpy;
    cookie->extension = event->extension;
    cookie->evtype = event->evtype;
    cookie->data = NULL;
    if (event->evtype == PresentCompleteNotify)
    {
        x.shown_serial = ((const xPresentCompleteNotify*)wire)->serial;
    }
    return True;
}

// Whether the server has Present, asking for its version as a client must before using it.
static bool present_init(void)
{
    Display* dpy = x.present_display;
    int opcode, event_base, error_base;
    if (!XQueryExtension(dpy, PRESENT_NAME, &opcode, &event_base, &error_base))
    {
        return false;
    }
    LockDisplay(dpy);
    xPresentQueryVersionReq* request;
    GetReq(PresentQueryVersion, request);
    request->reqType = (CARD8)opcode;
    request->presentReqType = X_PresentQueryVersion;
    request->majorVersion = PRESENT_MAJOR;
    request->minorVersion = PRESENT_MINOR;
    xPresentQueryVersionReply reply;
    const Status replied = _XReply(dpy, (xReply*)&reply, 0, xTrue);
    UnlockDisplay(dpy);
    SyncHandle();
    if (!replied)
    {
        return false;
    }
    XESetWireToEventCookie(dpy, opcode, &present_wire_to_cookie);
    x.present_opcode = opcode;
    return true;
}

// Asks for the window's PresentCompleteNotify events, on the presenter's connection.
static void present_select_input(void)
{
    Display* dpy = x.present_display;
    const XID eid = XAllocID(dpy);
    LockDisplay(dpy);
    xPresentSelectInputReq* request;
    GetReq(PresentSelectInput, request);
    request->reqType = (CARD8)x.present_opcode;
    request->presentReqType = X_PresentSelectInput;
    request->eid = (CARD32)eid;
    request->window = (CARD32)x.window;
    request->eventMask = PresentCompleteNotifyMask;
    UnlockDisplay(dpy);
    SyncHandle();
}

// Makes the pixmap the frame is drawn into as it is shown this size, if it isn't.
static void shown_pixmap_reserve(uint32_t width, uint32_t height)
{
    if (x.shown_pixmap != None && width == x.shown_width && height == x.shown_height)
    {
        return;
    }
#if LINUX_XRENDER
    if (x.shown_picture != None) { XRenderFreePicture(x.present_display, x.shown_picture); }
    x.shown_picture = None;
#endif
    if (x.shown_pixmap != None) { XFreePixmap(x.present_display, x.shown_pixmap); }
    x.shown_pixmap = XCreatePixmap(x.present_display, x.window, width, height, (unsigned)x.depth);
    x.shown_width = width;
    x.shown_height = height;
#if LINUX_XRENDER
    if (x.render)
    {
        x.shown_picture = XRenderCreatePicture(x.present_display, x.shown_pixmap, x.format, 0, NULL);
    }
#endif
}

static Bool present_completed(Display* display, XEvent* event, XPointer arg)
{
    SR_UNUSED(display);
    SR_UNUSED(arg);
    return event->type == GenericEvent && event->xcookie.extension == x.present_opcode && event->xcookie.evtype == PresentCompleteNotify;
}

// Copies the shown pixmap into the window at the next vblank, with its top-left corner here,
// and waits until it has been: a tenth of a second at most, as a window the compositor isn't
// showing may not be given vblanks. A copy, not a flip, so the pixmap can be drawn into once it
// completes. Completions of earlier presents that timed out are passed over.
static void present_shown_pixmap(int32_t window_x, int32_t window_y)
{
    Display* dpy = x.present_display;
    LockDisplay(dpy);
    xPresentPixmapReq* request;
    GetReq(PresentPixmap, request);
    request->reqType = (CARD8)x.present_opcode;
    request->presentReqType = X_PresentPixmap;
    request->window = (CARD32)x.window;
    request->pixmap = (CARD32)x.shown_pixmap;
    request->serial = ++x.present_serial;
    request->valid = None;
    request->update = None;
    request->x_off = (INT16)window_x;
    request->y_off = (INT16)window_y;
    request->target_crtc = None;
    request->wait_fence = None;
    request->idle_fence = None;
    request->options = PresentOptionCopy;
    request->target_msc = 0;            // the next vblank
    request->divisor = 0;
    request->remainder = 0;
    UnlockDisplay(dpy);
    SyncHandle();
    XFlush(dpy);

    const uint64_t until = desktop_clock_us() + 100000u;
    for (;;)
    {
        // Reading the events notes the serials that completed (present_wire_to_cookie).
        XEvent event;
        while (XCheckIfEvent(dpy, &event, &present_completed, NULL))
        {
        }
        if (x.shown_serial == x.present_serial)
        {
            return;
        }
        const uint64_t now = desktop_clock_us();
        if (now >= until)
        {
            return;
        }
        const int fd = ConnectionNumber(dpy);
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        struct timeval timeout = { 0, (suseconds_t)(until - now) };
        select(fd + 1, &fds, NULL, NULL, &timeout);
    }
}
#endif

// The presenter

// Paints the window's bars around the frame black, leaving the frame as it is: with Present,
// the new frame only replaces it at the vblank.
static void clear_bars(const present_job_t* job)
{
    // XClearArea takes a width or height of 0 as reaching the window's edge, so a bar with
    // none is skipped.
    Display* dpy = x.present_display;
    const desktop_layout_t* l = &job->layout;
    const int32_t below = l->shown_y + (int32_t)l->shown_height;
    const int32_t right = l->shown_x + (int32_t)l->shown_width;
    if (l->shown_y > 0) { XClearArea(dpy, x.window, 0, 0, job->window_width, (unsigned)l->shown_y, False); }
    if (below < (int32_t)job->window_height) { XClearArea(dpy, x.window, 0, below, job->window_width, job->window_height - (uint32_t)below, False); }
    if (l->shown_x > 0) { XClearArea(dpy, x.window, 0, l->shown_y, (unsigned)l->shown_x, l->shown_height, False); }
    if (right < (int32_t)job->window_width) { XClearArea(dpy, x.window, right, l->shown_y, job->window_width - (uint32_t)right, l->shown_height, False); }
}

// Scales a frame on the CPU, nearest, into an image the size it is shown at, and puts that into
// the target.
static void present_scaled(const x_image_t* frame, const present_job_t* job, Drawable target, int32_t target_x, int32_t target_y)
{
    const desktop_layout_t* l = &job->layout;
    if (x.scaled.image == NULL || l->shown_width > x.scaled.width || l->shown_height > x.scaled.height)
    {
        x_image_destroy(&x.scaled);
        x_image_create(&x.scaled, l->shown_width, l->shown_height);
    }
    x_image_wait(&x.scaled);
    const uint32_t* src = (const uint32_t*)frame->image->data;
    const uint32_t src_stride = (uint32_t)frame->image->bytes_per_line / sizeof(uint32_t);
    const uint32_t dst_stride = (uint32_t)x.scaled.image->bytes_per_line / sizeof(uint32_t);
    uint32_t* dst = (uint32_t*)x.scaled.image->data;
    for (uint32_t dy = 0; dy < l->shown_height; ++dy)
    {
        uint32_t sy = (uint32_t)((float)dy / l->scale);
        if (sy >= job->height) { sy = job->height - 1; }
        const uint32_t* s = src + (size_t)src_stride * sy;
        uint32_t* d = dst + (size_t)dst_stride * dy;
        if (dy > 0 && (uint32_t)((float)(dy - 1) / l->scale) == sy)
        {
            memcpy(d, d - dst_stride, l->shown_width * sizeof(uint32_t));
            continue;
        }
        for (uint32_t dx = 0; dx < l->shown_width; ++dx)
        {
            uint32_t sx = (uint32_t)((float)dx / l->scale);
            d[dx] = s[sx < job->width ? sx : job->width - 1];
        }
    }
    x_image_put(&x.scaled, target, target_x, target_y, l->shown_width, l->shown_height);
}

// Shows a frame in the window, scaled and centred (see layout), then waits until the server
// has read its image, so that it can be written again. With Present (vsync), it is drawn as it
// is shown into the shown pixmap, which is copied into the window at the next vblank;
// otherwise it is drawn into the window.
static void present(const present_job_t* job)
{
    x_image_t* frame = job->frame;
    const desktop_layout_t* l = &job->layout;
    if (job->clear)
    {
        clear_bars(job);
    }
    Drawable target = x.window;
    int32_t target_x = l->shown_x;
    int32_t target_y = l->shown_y;
#if LINUX_PRESENT
    if (x.present_vsync)
    {
        shown_pixmap_reserve(l->shown_width, l->shown_height);
        target = x.shown_pixmap;
        target_x = 0;
        target_y = 0;
    }
#endif
#if LINUX_XRENDER
    if (x.render)
    {
#if LINUX_PRESENT
        const Picture target_picture = x.present_vsync ? x.shown_picture : x.window_picture;
#else
        const Picture target_picture = x.window_picture;
#endif
        x_image_put(frame, x.frame_pixmap, 0, 0, job->width, job->height);
        if (x.frame_picture_scale != l->scale)
        {
            // The transform maps the window's pixels to the frame's.
            XTransform transform = { {
                { XDoubleToFixed(1.0 / l->scale), 0, 0 },
                { 0, XDoubleToFixed(1.0 / l->scale), 0 },
                { 0, 0, XDoubleToFixed(1.0) },
            } };
            XRenderSetPictureTransform(x.present_display, x.frame_picture, &transform);
            XRenderSetPictureFilter(x.present_display, x.frame_picture, l->scale >= 1.0f ? FilterNearest : FilterBilinear, NULL, 0);
            x.frame_picture_scale = l->scale;
        }
        XRenderComposite(x.present_display, PictOpSrc, x.frame_picture, None, target_picture, 0, 0, 0, 0, target_x, target_y, l->shown_width, l->shown_height);
    }
    else
#endif
    if (l->scale == 1.0f)
    {
        x_image_put(frame, target, target_x, target_y, job->width, job->height);
    }
    else
    {
        present_scaled(frame, job, target, target_x, target_y);
    }
#if LINUX_PRESENT
    if (x.present_vsync)
    {
        present_shown_pixmap(l->shown_x, l->shown_y);
    }
#endif
    XFlush(x.present_display);
    x_image_wait(frame);
}

// The presenter's thread runs until the process exits: nothing needs it stopped before then.
static void* presenter(void* data)
{
    SR_UNUSED(data);
    for (;;)
    {
        while (sem_wait(&x.present_start) != 0) {}
        present(&x.present_job);
        sem_post(&x.present_done);
    }
    return NULL;
}

// Waits until the frame last presented has been shown and the server has read it: then the
// images and the presenter's connection are the app's thread's until the next start.
static void present_wait(void)
{
    if (x.presenting && x.present_threaded)
    {
        while (sem_wait(&x.present_done) != 0) {}
    }
    x.presenting = false;
}

// Starts presenting a frame, as it is laid out now, once the last has been: on the
// presenter's thread, or without one, before returning.
static void present_frame(x_image_t* frame)
{
    present_wait();
    x.present_job.frame = frame;
    x.present_job.layout = x.layout;
    x.present_job.width = x.width;
    x.present_job.height = x.height;
    x.present_job.window_width = x.window_width;
    x.present_job.window_height = x.window_height;
    x.present_job.clear = x.clear;
    x.clear = false;
    x.presenting = true;
    if (x.present_threaded)
    {
        sem_post(&x.present_start);
    }
    else
    {
        present(&x.present_job);
    }
}

// Presents the frame just sent. The next frame goes into the other image.
static void present_start(void)
{
    x_image_t* frame = &x.frames[x.frame_next];
    x.frame_next ^= 1;
    x.shown = true;
    present_frame(frame);
}

// Presents the last frame again, for a window exposed or laid out anew while the app sends
// nothing new, as an app that skips frames showing the same does: a window shows a frame only
// as it is presented.
static void present_again(void)
{
    present_frame(&x.frames[x.frame_next ^ 1]);
}

// APP_RESIZE_FOLLOW: gives the display the size layout worked out, if it has changed, between
// frames. The frame images only grow, to the next multiple of 256 pixels each way, so that
// dragging the window's edge only makes a new one now and then.
static void apply_size(void)
{
    if (x.layout.target_width == x.width && x.layout.target_height == x.height)
    {
        return;
    }
    if (!sr_display_resize(x.display_sr, (uint16_t)x.layout.target_width, (uint16_t)x.layout.target_height))
    {
        return;
    }
    x.width = x.layout.target_width;
    x.height = x.layout.target_height;
    if (x.width > x.frames[0].width || x.height > x.frames[0].height)
    {
        const uint32_t w = desktop_grow(x.width, x.frames[0].width);
        const uint32_t h = desktop_grow(x.height, x.frames[0].height);
        present_wait();
        for (uint32_t i = 0; i < 2; ++i)
        {
            x_image_destroy(&x.frames[i]);
            x_image_create(&x.frames[i], w, h);
        }
        x.shown = false;
#if LINUX_XRENDER
        if (x.render)
        {
            render_frame_destroy();
            render_frame_create();
        }
#endif
    }
    desktop_event(&(app_event_t){ .resize = { APP_EVENT_RESIZED, (uint16_t)x.width, (uint16_t)x.height } });
}

// The display

static void display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x0, int16_t y0, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    // Not the image the presenter may be showing.
    const XImage* image = x.frames[x.frame_next].image;
    uint8_t* base = (uint8_t*)image->data;
    const size_t stride = (size_t)image->bytes_per_line;
    // x.swap: the server's byte order isn't this machine's.
    desktop_convert(base + stride * (uint32_t)y0 + 4 * (uint32_t)x0, stride, pixels, pitch, w, h, 0, x.swap);
    if (y0 + h < (int32_t)x.height)
    {
        return;
    }
    present_start();
}

static void display_destroy(sr_display_t* display)
{
    SR_UNUSED(display);
    present_wait();
#if LINUX_XRENDER
    if (x.render)
    {
        render_frame_destroy();
        XRenderFreePicture(x.present_display, x.window_picture);
    }
#endif
#if LINUX_PRESENT
#if LINUX_XRENDER
    if (x.shown_picture != None) { XRenderFreePicture(x.present_display, x.shown_picture); }
#endif
    if (x.shown_pixmap != None) { XFreePixmap(x.present_display, x.shown_pixmap); }
#endif
    x_image_destroy(&x.scaled);
    x_image_destroy(&x.frames[0]);
    x_image_destroy(&x.frames[1]);
    XFreeGC(x.present_display, x.present_gc);
    XCloseDisplay(x.present_display);
    XDestroyWindow(x.display, x.window);
    x.display_sr = NULL;
}

// How small the window can be: half a screen pixel per backbuffer pixel, or with
// APP_RESIZE_FOLLOW, 160x120.
static void set_min_size(void)
{
    XSizeHints* hints = XAllocSizeHints();
    hints->flags = PMinSize;
    hints->min_width = x.follow ? 160 : (int)((x.width + 1) / 2);
    hints->min_height = x.follow ? 120 : (int)((x.height + 1) / 2);
    XSetWMNormalHints(x.display, x.window, hints);
    XFree(hints);
}

#if LINUX_XINPUT
// Asks for the window's trackpad pinches, where the server has XInput 2.4's gestures.
static void xinput_init(void)
{
    int opcode, event_base, error_base;
    if (!XQueryExtension(x.display, "XInputExtension", &opcode, &event_base, &error_base))
    {
        return;
    }
    int major = 2;
    int minor = 4;
    if (XIQueryVersion(x.display, &major, &minor) != Success || major < 2 || (major == 2 && minor < 4))
    {
        return;
    }
    unsigned char bits[XIMaskLen(XI_LASTEVENT)] = { 0 };
    // The server refuses the three of a pinch unless they are asked for together.
    XISetMask(bits, XI_GesturePinchBegin);
    XISetMask(bits, XI_GesturePinchUpdate);
    XISetMask(bits, XI_GesturePinchEnd);
    XIEventMask mask = { .deviceid = XIAllMasterDevices, .mask_len = (int)sizeof(bits), .mask = bits };
    XISelectEvents(x.display, x.window, &mask, 1);
    x.xinput_opcode = opcode;
}
#endif

// Makes the window and the display, from the app's config.
static sr_display_t* create_display(const app_config_t* config)
{
    uint32_t width, height;
    desktop_config_size(config, &width, &height);
    x.width = width;
    x.height = height;

    // The window at the pixel size, or at the largest that fits on the screen.
    desktop_window_size(width, height, pixel_size(), (uint32_t)DisplayWidth(x.display, x.screen), (uint32_t)DisplayHeight(x.display, x.screen), &x.window_width, &x.window_height);

    XSetWindowAttributes attributes;
    attributes.background_pixel = BlackPixel(x.display, x.screen);
    attributes.bit_gravity = ForgetGravity;
    attributes.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | FocusChangeMask | PropertyChangeMask;
    x.window = XCreateWindow(x.display, RootWindow(x.display, x.screen), 0, 0, x.window_width, x.window_height, 0, x.depth, InputOutput, x.visual, CWBackPixel | CWBitGravity | CWEventMask, &attributes);

    // Its title, its close button, and how small it can be.
    XStoreName(x.display, x.window, config->title);
    XChangeProperty(x.display, x.window, XInternAtom(x.display, "_NET_WM_NAME", False), x.utf8_string, 8, PropModeReplace, (const unsigned char*)config->title, (int)strlen(config->title));
    XSetWMProtocols(x.display, x.window, &x.wm_delete_window, 1);
    set_min_size();
#if LINUX_XINPUT
    xinput_init();
#endif
    // What the window manager knows it by, whatever its title.
    XClassHint* class_hint = XAllocClassHint();
    class_hint->res_name = x.name;
    class_hint->res_class = x.name;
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

    if (!x_image_create(&x.frames[0], width, height) || !x_image_create(&x.frames[1], width, height))
    {
        return NULL;
    }
#if LINUX_XRENDER
    if (x.render)
    {
        x.window_picture = XRenderCreatePicture(x.present_display, x.window, x.format, 0, NULL);
        render_frame_create();
    }
#endif
#if LINUX_PRESENT
    // Vsync from the display's vblank, where the server has Present.
    x.present_vsync = x.vsync && present_init();
    if (x.present_vsync)
    {
        present_select_input();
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
    // 3D drawn into the display shares its work between the pool's threads.
    display->run = &platform_run_parallel;
    display->run_threads = platform_thread_count();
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
            desktop_event(&(app_event_t){ .text = { APP_EVENT_TEXT, c } });
        }
    }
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
    desktop_event(&(app_event_t){ .type = hidden ? APP_EVENT_SUSPENDED : APP_EVENT_RESUMED });
}

// Whether the window manager has the window maximised (both ways) or full screen, from its
// _NET_WM_STATE.
static bool window_fills_screen(void)
{
    Atom type;
    int format;
    unsigned long count, after;
    unsigned char* data = NULL;
    if (XGetWindowProperty(x.display, x.window, x.wm_state, 0, 64, False, XA_ATOM, &type, &format, &count, &after, &data) != Success || data == NULL)
    {
        return false;
    }
    bool horizontal = false, vertical = false, fullscreen = false;
    if (type == XA_ATOM && format == 32)
    {
        const Atom* states = (const Atom*)data;
        for (unsigned long i = 0; i < count; ++i)
        {
            horizontal = horizontal || states[i] == x.wm_state_maximized_horz;
            vertical = vertical || states[i] == x.wm_state_maximized_vert;
            fullscreen = fullscreen || states[i] == x.wm_state_fullscreen;
        }
    }
    XFree(data);
    return fullscreen || (horizontal && vertical);
}

// Sizes the window for the backbuffer at the pixel size, or the largest that fits on the
// screen, unless it fills the screen. It lays out for the size asked for straight away: with
// APP_RESIZE_FOLLOW, the size it had would turn the backbuffer back until the server answers.
static void fit_window(void)
{
    if (x.fills_screen)
    {
        return;
    }
    desktop_window_size(x.width, x.height, pixel_size(), (uint32_t)DisplayWidth(x.display, x.screen), (uint32_t)DisplayHeight(x.display, x.screen), &x.window_width, &x.window_height);
    XResizeWindow(x.display, x.window, x.window_width, x.window_height);
    layout();
}

// Ctrl-0 to 4 (the number row's, wherever the layout puts the digits): the pixel size, 0 for
// automatic (the desktop's scale). With APP_RESIZE_FIXED this sizes the window for it, unless
// the window fills the screen: that it keeps, and shows the frame at the pixel size (or less, if
// that doesn't fit), centred. With APP_RESIZE_FOLLOW it changes the backbuffer's size, not the
// window's.
static void set_pixel_size(uint32_t size)
{
    x.chosen_pixel_size = size;
    layout();
    if (!x.follow)
    {
        fit_window();
    }
}

// The pixel size a key chooses (see set_pixel_size), or -1 if it isn't one of those keys.
static int32_t key_pixel_size(const XKeyEvent* event)
{
    // The row's keycodes are 1 to 9, then 0.
    const int32_t size = event->keycode == 19 ? 0 : (int32_t)event->keycode - 9;
    if ((event->state & (ControlMask | Mod1Mask)) != ControlMask || event->keycode < 10 || size > DESKTOP_PIXEL_SIZE_MAX)
    {
        return -1;
    }
    return size;
}

#if LINUX_XINPUT
// Hands the app a pinch's change of scale: X gives each update's scale since the pinch began.
static void xinput_event(XGenericEventCookie* cookie)
{
    if (cookie->extension != x.xinput_opcode || !XGetEventData(x.display, cookie))
    {
        return;
    }
    const XIGesturePinchEvent* pinch = (const XIGesturePinchEvent*)cookie->data;
    if (cookie->evtype == XI_GesturePinchBegin)
    {
        x.pinch_scale = pinch->scale;
    }
    else if (cookie->evtype == XI_GesturePinchUpdate && pinch->scale > 0.0 && x.pinch_scale > 0.0)
    {
        desktop_event(&(app_event_t){ .zoom = { APP_EVENT_ZOOM, (float)(pinch->scale / x.pinch_scale) } });
        x.pinch_scale = pinch->scale;
    }
    XFreeEventData(x.display, cookie);
}
#endif

// Hands the app one X event.
static void handle_event(XEvent* event)
{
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
        // The pixel size's keys are the platform's, as they are the View menu's on macOS.
        const int32_t size = key_pixel_size(&event->xkey);
        if (size >= 0)
        {
            if (down && !repeat) { set_pixel_size((uint32_t)size); }
            break;
        }
        const int32_t key = key_app_key(&event->xkey);
        if (key >= 0)
        {
            desktop_event(&(app_event_t){ .key = { down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, (app_key_t)key, repeat } });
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
                desktop_event(&(app_event_t){ .scroll = { APP_EVENT_SCROLL, dx, dy } });
            }
            break;
        }
        const app_mouse_button_t button = b->button == 1 ? APP_MOUSE_LEFT : b->button == 2 ? APP_MOUSE_MIDDLE : APP_MOUSE_RIGHT;
        if (b->button > 3) { break; }
        if (down)
        {
            // A press soon after the last, near it, is the next click.
            desktop_click(&x.clicks, b->button, (uint32_t)b->time, b->x, b->y, 399, 3, 3);
        }
        int32_t bx, by;
        desktop_layout_point(&x.layout, (float)b->x, (float)b->y, &bx, &by);
        desktop_event(&(app_event_t){ .mouse_button = { down ? APP_EVENT_MOUSE_DOWN : APP_EVENT_MOUSE_UP, bx, by, button, x.clicks.count } });
        break;
    }
    case MotionNotify:
    {
        int32_t mx, my;
        desktop_layout_point(&x.layout, (float)event->xmotion.x, (float)event->xmotion.y, &mx, &my);
        desktop_event(&(app_event_t){ .mouse_move = { APP_EVENT_MOUSE_MOVE, mx, my } });
        break;
    }
    case ConfigureNotify:
        if ((uint32_t)event->xconfigure.width != x.window_width || (uint32_t)event->xconfigure.height != x.window_height)
        {
            x.window_width = (uint32_t)event->xconfigure.width;
            x.window_height = (uint32_t)event->xconfigure.height;
            layout();
        }
        break;
    case PropertyNotify:
        if (event->xproperty.atom == x.wm_state)
        {
            const bool fills = window_fills_screen();
            if (fills != x.fills_screen)
            {
                x.fills_screen = fills;
                layout();
            }
        }
        break;
    case Expose: x.clear = true; break;
    case UnmapNotify: set_suspended(true); break;
    case MapNotify: set_suspended(false); break;
    case FocusIn:
        if (x.input_context != NULL) { XSetICFocus(x.input_context); }
        desktop_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
        break;
    case FocusOut:
        if (x.input_context != NULL) { XUnsetICFocus(x.input_context); }
        // Keys down now won't report going up here: the app lets go of them, and so does this.
        memset(x.keys_down, 0, sizeof(x.keys_down));
        desktop_event(&(app_event_t){ .type = APP_EVENT_UNFOCUSED });
        break;
    case ClientMessage:
        if (event->xclient.message_type == x.wm_protocols && (Atom)event->xclient.data.l[0] == x.wm_delete_window)
        {
            desktop_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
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
#if LINUX_XINPUT
    case GenericEvent:
        xinput_event(&event->xcookie);
        break;
#endif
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
    const uint64_t now = desktop_clock_us();
    if (now >= until)
    {
        return;
    }
    struct timeval timeout = { (time_t)((until - now) / 1000000u), (suseconds_t)((until - now) % 1000000u) };
    select(fd + 1, &fds, NULL, NULL, &timeout);
}

// Platform

void platform_screen(platform_screen_t* screen)
{
    screen->scale = x.layout.scale;
    screen->inset_left = 0;
    screen->inset_top = 0;
    screen->inset_right = 0;
    screen->inset_bottom = 0;
    screen->rotation = x.display_sr != NULL ? x.display_sr->rotation : sr_display_rotation_0;
}

// By 90 or 270 degrees, exchanges the backbuffer's width and height (as apply_size changes
// them) and sizes the window for them. With APP_RESIZE_FOLLOW the backbuffer then follows the
// window as ever.
bool platform_set_rotation(sr_display_rotation_t rotation)
{
    assert(x.display_sr != NULL);
    const sr_display_rotation_t previous = x.display_sr->rotation;
    // Before the resize event, which may ask platform_screen.
    x.display_sr->rotation = rotation;
    if (!desktop_rotation_exchanges(previous, rotation))
    {
        return true;
    }
    const uint32_t width = x.height;
    const uint32_t height = x.width;
    x.layout.target_width = width;
    x.layout.target_height = height;
    apply_size();
    if (x.width != width || x.height != height)
    {
        x.display_sr->rotation = previous;
        layout();
        return false;
    }
    layout();
    set_min_size();
    fit_window();
    return true;
}

void platform_quit(void)
{
    x.quitting = true;
}

// The loop resets X's screen saver, which DPMS times from too, every so often. Every 30
// seconds: the shortest timeout X's screen saver takes is a minute.
#define LINUX_SCREEN_SAVER_RESET_US (30u * 1000000u)

// A desktop's own idle timer (GNOME's, under Wayland) doesn't hear of X's screen saver, so the
// screen is also inhibited through org.freedesktop.ScreenSaver on the session bus, which GNOME,
// KDE and others provide. libdbus is loaded with dlopen, and its few functions declared here,
// so the build needs neither its headers nor the library: without it, or without a session
// bus, only X's screen saver is held off. The connection is private to this file, and the
// service drops the inhibit when it closes, at exit or a crash.
typedef struct dbus_connection_t dbus_connection_t;
typedef struct dbus_message_t dbus_message_t;
#define DBUS_BUS_SESSION 0
#define DBUS_TYPE_INVALID 0
#define DBUS_TYPE_STRING ((int)'s')
#define DBUS_TYPE_UINT32 ((int)'u')
#define DBUS_TIMEOUT_MS 1000            // for a reply: the service answers at once
static struct
{
    bool loaded;                        // tried to load libdbus and connect
    dbus_connection_t* connection;      // NULL if either failed
    uint32_t cookie;                    // Inhibit's, 0 when not inhibited
    dbus_connection_t* (*bus_get_private)(int type, void* error);
    void (*connection_set_exit_on_disconnect)(dbus_connection_t* connection, uint32_t exit);
    dbus_message_t* (*message_new_method_call)(const char* destination, const char* path, const char* interface, const char* method);
    uint32_t (*message_append_args)(dbus_message_t* message, int first_type, ...);
    dbus_message_t* (*connection_send_with_reply_and_block)(dbus_connection_t* connection, dbus_message_t* message, int timeout_ms, void* error);
    uint32_t (*message_get_args)(dbus_message_t* message, void* error, int first_type, ...);
    void (*message_unref)(dbus_message_t* message);
} dbus;

// Connects to the session bus the first time, false if there is none to reach. Only where the
// session names its bus: libdbus would otherwise start one (dbus-launch).
static bool dbus_connect(void)
{
    if (dbus.loaded)
    {
        return dbus.connection != NULL;
    }
    dbus.loaded = true;
    if (getenv("DBUS_SESSION_BUS_ADDRESS") == NULL)
    {
        return false;
    }
    void* library = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
    if (library == NULL)
    {
        return false;
    }
    // Copied in: ISO C has no cast from dlsym's object pointer to a function pointer.
    struct { const char* name; void* function; } symbols[] =
    {
        { "dbus_bus_get_private", &dbus.bus_get_private },
        { "dbus_connection_set_exit_on_disconnect", &dbus.connection_set_exit_on_disconnect },
        { "dbus_message_new_method_call", &dbus.message_new_method_call },
        { "dbus_message_append_args", &dbus.message_append_args },
        { "dbus_connection_send_with_reply_and_block", &dbus.connection_send_with_reply_and_block },
        { "dbus_message_get_args", &dbus.message_get_args },
        { "dbus_message_unref", &dbus.message_unref },
    };
    for (uint32_t i = 0; i < sizeof(symbols) / sizeof(symbols[0]); i++)
    {
        void* symbol = dlsym(library, symbols[i].name);
        if (symbol == NULL)
        {
            dlclose(library);
            return false;
        }
        memcpy(symbols[i].function, &symbol, sizeof(symbol));
    }
    // A NULL error is libdbus's way to ignore one.
    dbus.connection = dbus.bus_get_private(DBUS_BUS_SESSION, NULL);
    if (dbus.connection == NULL)
    {
        return false;
    }
    // libdbus's default is to exit the process when the bus goes.
    dbus.connection_set_exit_on_disconnect(dbus.connection, 0);
    return true;
}

// Calls org.freedesktop.ScreenSaver's Inhibit or UnInhibit, waiting for its reply: Inhibit's
// cookie, 0 if the call failed (or for UnInhibit).
static uint32_t dbus_screen_saver_call(bool inhibit)
{
    dbus_message_t* message = dbus.message_new_method_call("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver", inhibit ? "Inhibit" : "UnInhibit");
    if (message == NULL)
    {
        return 0;
    }
    const char* name = x.name;
    const char* reason = "Keeping the screen on";
    const uint32_t appended = inhibit
        ? dbus.message_append_args(message, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &reason, DBUS_TYPE_INVALID)
        : dbus.message_append_args(message, DBUS_TYPE_UINT32, &dbus.cookie, DBUS_TYPE_INVALID);
    uint32_t cookie = 0;
    if (appended)
    {
        dbus_message_t* reply = dbus.connection_send_with_reply_and_block(dbus.connection, message, DBUS_TIMEOUT_MS, NULL);
        if (reply != NULL)
        {
            if (inhibit && !dbus.message_get_args(reply, NULL, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID))
            {
                cookie = 0;
            }
            dbus.message_unref(reply);
        }
    }
    dbus.message_unref(message);
    return cookie;
}

void platform_keep_screen_on(bool on)
{
    x.screen_kept_on = on;
    if (on == (dbus.cookie != 0) || !dbus_connect())
    {
        return;
    }
    if (on)
    {
        dbus.cookie = dbus_screen_saver_call(true);
    }
    else
    {
        dbus_screen_saver_call(false);
        dbus.cookie = 0;
    }
}

// A power supply's file (/sys/class/power_supply/<supply>/<name>), its first line without
// the newline: false if it can't be read.
static bool power_supply_read(const char* supply, const char* name, char* text, uint32_t size)
{
    char path[320];
    snprintf(path, sizeof(path), "/sys/class/power_supply/%s/%s", supply, name);
    FILE* file = fopen(path, "r");
    if (file == NULL)
    {
        return false;
    }
    const bool read = fgets(text, (int)size, file) != NULL;
    fclose(file);
    if (!read)
    {
        return false;
    }
    text[strcspn(text, "\n")] = 0;
    return true;
}

// The system's battery is the first of type Battery that isn't a device's (a mouse's, whose
// scope is Device); external power is any mains, USB or wireless supply that is online. With no
// battery, the power is external.
bool platform_power(platform_power_t* power)
{
    assert(power != NULL);
    DIR* supplies = opendir("/sys/class/power_supply");
    if (supplies == NULL)
    {
        return false;
    }
    bool external = false;
    bool battery = false;
    int32_t percent = -1;
    int32_t millivolts = 0;
    char status[32] = "";
    char text[32];
    for (struct dirent* entry = readdir(supplies); entry != NULL; entry = readdir(supplies))
    {
        const char* supply = entry->d_name;
        if (supply[0] == '.' || !power_supply_read(supply, "type", text, sizeof(text)))
        {
            continue;
        }
        if (strcmp(text, "Battery") == 0)
        {
            if (battery || (power_supply_read(supply, "scope", text, sizeof(text)) && strcmp(text, "Device") == 0)
                || (power_supply_read(supply, "present", text, sizeof(text)) && strcmp(text, "0") == 0))
            {
                continue;
            }
            battery = true;
            if (power_supply_read(supply, "capacity", text, sizeof(text)))
            {
                const int64_t value = strtoll(text, NULL, 10);
                percent = value < 0 ? 0 : (value > 100 ? 100 : (int32_t)value);
            }
            // In microvolts.
            if (power_supply_read(supply, "voltage_now", text, sizeof(text)))
            {
                const int64_t value = strtoll(text, NULL, 10) / 1000;
                millivolts = value > 0 && value <= UINT16_MAX ? (int32_t)value : 0;
            }
            if (!power_supply_read(supply, "status", status, sizeof(status)))
            {
                status[0] = 0;
            }
        }
        else if (strcmp(text, "Mains") == 0 || strncmp(text, "USB", 3) == 0 || strcmp(text, "Wireless") == 0)
        {
            external = external || (power_supply_read(supply, "online", text, sizeof(text)) && strcmp(text, "1") == 0);
        }
    }
    closedir(supplies);
    platform_power_source_t source = PLATFORM_POWER_EXTERNAL;
    if (battery)
    {
        if (strcmp(status, "Charging") == 0)
        {
            source = PLATFORM_POWER_CHARGING;
        }
        else if (strcmp(status, "Discharging") == 0)
        {
            source = PLATFORM_POWER_BATTERY;
        }
        else if (strcmp(status, "Full") != 0 && strcmp(status, "Not charging") != 0 && !external)
        {
            source = PLATFORM_POWER_UNKNOWN;
        }
    }
    power->source = source;
    power->battery_percent = (int8_t)percent;
    power->battery_millivolts = (uint16_t)millivolts;
    return true;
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
    const uint64_t until = desktop_clock_us() + 250000u;
    bool answered = false;
    while (!(answered = XCheckIfEvent(x.display, &event, &selection_notified, NULL)) && desktop_clock_us() < until)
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
// 192 at 200%); 1 if X doesn't say.
static float desktop_scale(void)
{
    const char* resources = XResourceManagerString(x.display);
    if (resources == NULL)
    {
        return 1.0f;
    }
    float scale = 1.0f;
    XrmInitialize();
    XrmDatabase database = XrmGetStringDatabase(resources);
    char* type = NULL;
    XrmValue value;
    if (database != NULL && XrmGetResource(database, "Xft.dpi", "Xft.Dpi", &type, &value) && value.addr != NULL)
    {
        const double dpi = atof(value.addr);
        if (dpi >= 96.0) { scale = (float)(dpi / 96.0); }
    }
    if (database != NULL) { XrmDestroyDatabase(database); }
    return scale;
}

// A folder by the XDG Base Directory rules into path: the variable's, if it is an absolute
// path, or else fallback under $HOME; then the app's name. NULL if neither is set.
static const char* xdg_folder(char* path, const char* variable, const char* fallback, const char* name)
{
    const char* base = getenv(variable);
    const char* home = getenv("HOME");
    int length = -1;
    if (base != NULL && base[0] == '/')
    {
        length = snprintf(path, DESKTOP_PATH_SIZE, "%s/%s", base, name);
    }
    else if (home != NULL && home[0] == '/')
    {
        length = snprintf(path, DESKTOP_PATH_SIZE, "%s/%s/%s", home, fallback, name);
    }
    return length > 0 && length < DESKTOP_PATH_SIZE ? path : NULL;
}

// The app's folders (desktop_files_init): <executable>_resources/ beside the executable (as
// build.sh puts every app in one folder), the rest by XDG.
static void files_init(const char* name)
{
    char resources[DESKTOP_PATH_SIZE];
    char data[DESKTOP_PATH_SIZE];
    char cache[DESKTOP_PATH_SIZE];
    const char* resources_path = NULL;
    const ssize_t room = (ssize_t)(DESKTOP_PATH_SIZE - sizeof("_resources"));
    const ssize_t length = readlink("/proc/self/exe", resources, (size_t)room);
    if (length > 0 && length < room)
    {
        memcpy(resources + length, "_resources", sizeof("_resources"));
        resources_path = resources;
    }
    desktop_files_init(resources_path, xdg_folder(data, "XDG_DATA_HOME", ".local/share", name), xdg_folder(cache, "XDG_CACHE_HOME", ".cache", name));
}

int main(int argc, char* argv[])
{
    desktop_app_name(argv[0], x.name, sizeof(x.name));
    files_init(x.name);

    // For the input method's UTF-8.
    setlocale(LC_CTYPE, "");
    XSetLocaleModifiers("");

    // Two threads use Xlib, each on a connection of its own: Xlib's own state is shared.
    XInitThreads();
    x.display = XOpenDisplay(NULL);
    x.present_display = x.display != NULL ? XOpenDisplay(DisplayString(x.display)) : NULL;
    if (x.display == NULL || x.present_display == NULL)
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
    // The presenter's connection, which the frame's images, pixmap and pictures are made on.
    x.present_visual = DefaultVisual(x.present_display, x.screen);
    x.present_gc = XCreateGC(x.present_display, RootWindow(x.present_display, x.screen), 0, NULL);
    x.shm = XShmQueryExtension(x.present_display);
    x.completion = XShmGetEventBase(x.present_display) + ShmCompletion;
#if LINUX_XRENDER
    int render_event, render_error;
    x.render = XRenderQueryExtension(x.present_display, &render_event, &render_error);
    if (x.render)
    {
        x.format = XRenderFindVisualFormat(x.present_display, x.present_visual);
        x.render = x.format != NULL;
    }
#endif
    sem_init(&x.present_start, 0, 0);
    sem_init(&x.present_done, 0, 0);
    x.present_threaded = pthread_create(&x.present_thread, NULL, &presenter, NULL) == 0;
    x.wm_protocols = XInternAtom(x.display, "WM_PROTOCOLS", False);
    x.wm_delete_window = XInternAtom(x.display, "WM_DELETE_WINDOW", False);
    x.wm_state = XInternAtom(x.display, "_NET_WM_STATE", False);
    x.wm_state_maximized_horz = XInternAtom(x.display, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    x.wm_state_maximized_vert = XInternAtom(x.display, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    x.wm_state_fullscreen = XInternAtom(x.display, "_NET_WM_STATE_FULLSCREEN", False);
    x.clipboard = XInternAtom(x.display, "CLIPBOARD", False);
    x.utf8_string = XInternAtom(x.display, "UTF8_STRING", False);
    x.targets = XInternAtom(x.display, "TARGETS", False);
    x.selection_property = XInternAtom(x.display, "SR_BACKBUFFER_SELECTION", False);
    // Auto-repeat as presses alone, not releases and presses.
    Bool detectable;
    XkbSetDetectableAutoRepeat(x.display, True, &detectable);

    app_config_t config;
    desktop_config_init(&config, x.name, LINUX_DEFAULT_WIDTH, LINUX_DEFAULT_HEIGHT, LINUX_DEFAULT_PIXEL_SIZE);
    app_configure(&config);
    desktop_snapshot_size(&config, argc, (const char* const*)argv);
    x.vsync = config.vsync;
    x.follow = config.resize == APP_RESIZE_FOLLOW;
    x.chosen_pixel_size = config.pixel_size;
    x.desktop_scale = desktop_scale();

    sr_display_t* display = create_display(&config);
    if (display == NULL)
    {
        fprintf(stderr, "Can't make the window and display\n");
        return 1;
    }
    {
        char line[224];
        snprintf(line, sizeof(line), "X: MIT-SHM %s, RENDER %s, presenter thread %s, vsync %s, desktop scale %.2f, pixel size %u%s\n", x.shm ? "yes" : "no",
#if LINUX_XRENDER
                 x.render ? "yes" : "no (not on the server)"
#else
                 "no (built without it)"
#endif
                 , x.present_threaded ? "yes" : "no",
#if LINUX_PRESENT
                 !x.vsync ? "off" : x.present_vsync ? "Present" : "timer (no Present on the server)",
#else
                 !x.vsync ? "off" : "timer (built without Present)",
#endif
                 x.desktop_scale, (unsigned)pixel_size(), x.chosen_pixel_size == 0 ? " (automatic)" : "");
        platform_log(line);
    }
    desktop_snapshot(display, &config, argc, (const char* const*)argv);
    desktop_trace(argc, (const char* const*)argv);
    app_init(display);

    const uint64_t period = 1000000u / LINUX_REFRESH_HZ;
    uint64_t next = desktop_clock_us();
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
            next = desktop_clock_us();
            continue;
        }
#if LINUX_PRESENT
        // With Present, the presenter paces frames to the vblank: the next frame's present
        // waits for the last to be shown.
        if (x.vsync && !x.present_vsync)
#else
        if (x.vsync)
#endif
        {
            // Until the next tick, handing the app events as they come.
            while (!x.quitting && desktop_clock_us() < next)
            {
                wait_for_events(next);
                pump_events();
            }
            next += period;
            const uint64_t now = desktop_clock_us();
            if (next < now) { next = now + period; }
            if (x.quitting || x.suspended) { continue; }
        }
        if (x.follow)
        {
            apply_size();
        }
        if (x.screen_kept_on && desktop_clock_us() - x.screen_saver_reset_us >= LINUX_SCREEN_SAVER_RESET_US)
        {
            XResetScreenSaver(x.display);
            x.screen_saver_reset_us = desktop_clock_us();
        }
        SR_PROBE_BEGIN(frame);
        app_frame();
        SR_PROBE_END(frame);
        // Still to clear: the app sent no frame, which would have.
        if (x.clear && x.shown) { present_again(); }
        desktop_frame_end();
    }

    desktop_loop_end();
    app_cleanup();
    sr_display_destroy(display);
    if (x.input_context != NULL) { XDestroyIC(x.input_context); }
    if (x.input_method != NULL) { XCloseIM(x.input_method); }
    free(x.clipboard_text);
    free(x.paste_text);
    XCloseDisplay(x.display);
    return 0;
}
