// The macOS platform layer for an app (app.h; apps/demo/app.c is the test app), on AppKit alone
// but for IOKit's power sources (platform_power): the entry point and its loop, a window whose
// view shows the display's frames, and events (app_event): keyboard and mouse input, and the
// window's and app's lifecycle (resized, minimised or hidden, focus, quit requested). The clock
// and the thread pool are platforms/posix/platform_posix.c's.
//
// main() asks the app how it wants its display (app_configure), makes the window and the
// display from that and gives it to the app (app_init), then runs the loop itself, as the
// ESP32's loop() does: it takes the events AppKit has queued (with the config's vsync,
// waiting until the view's display link has fired since the last frame), then has the app
// draw a frame (app_frame). The display (sr_display_create) sends each frame,
// or each band of it, into an IOSurface of 32-bit pixels (converted from 565 ones on the
// platform's threads, desktop_convert, unless the build is SR_PIXEL_XRGB8888), and once its last
// row is in, a layer in the view shows that surface. The surface goes to the window server as it
// is: a CGImage was copied when the layer was given it, which took 2.6 ms of a frame on an M3
// Pro (1280x720), against 0.45 ms to convert it from 565 on one thread.
//
// The pixel size (the config's, then the View menu's Command-0 to 4) is how many screen
// pixels across each backbuffer pixel takes: 0, automatic, is the scale of the display the window
// is on, and changes with it. The config's resize picks what resizing the window does:
// - APP_RESIZE_FIXED: the backbuffer keeps its size, and the layer shows it at the largest
//   whole number of screen pixels per pixel that fits the window (or smoothly down, if even 1
//   doesn't), centred, so its pixels are square and evenly sized; the pixel size sizes the
//   window.
// - APP_RESIZE_FOLLOW: the backbuffer takes the window's size divided by the pixel size
//   (sr_display_resize, between frames), shown at the pixel size; the pixel size changes the
//   backbuffer's size, not the window's.
#import <Cocoa/Cocoa.h>
#import <IOKit/ps/IOPowerSources.h>
#import <IOKit/ps/IOPSKeys.h>
#import <IOSurface/IOSurface.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "app.h"
#include "platform.h"
#include "platform_desktop.h"
#include "config.h"

static bool vsync = true;               // the config's: wait for the display link before each frame
static bool follow = false;             // the config's resize is APP_RESIZE_FOLLOW
static bool quitting = false;           // the app called platform_quit
static bool suspended = false;          // the window is minimised or the app hidden: no frames
static bool taking_frames = false;      // --snap or --record: frames wait for nothing
static bool frame_due = false;          // the display link has fired since the last frame
static bool started = false;            // app_init has returned: focus changes reach the app
static bool focused = false;            // the window is key, which it becomes before app_init
static char app_name[256];              // desktop_app_name

// How many surfaces a view cycles through. The window server holds on to a surface for a
// while after the layer is given the next: on an M3 Pro at 120 Hz, with three, all those not
// on screen were still in use at the start of 1% of frames drawn in step with the refresh and
// 15% of frames drawn as fast as they could be; with four, never.
#define VIEW_SURFACES 4

// The display's view, which is also its data (sr_display_t::data). Each frame goes into a
// surface the window server isn't using, so that it never shows a frame half drawn.
@interface BackbufferView : NSView <NSMenuItemValidation>
{
    uint32_t width;                     // the backbuffer's size
    uint32_t height;
    desktop_layout_t layout;            // where the image is shown, in screen pixels: from layoutImage
    IOSurfaceRef surfaces[VIEW_SURFACES];
    uint32_t surface_width;             // the surfaces' size: at least the backbuffer's
    uint32_t surface_height;
    uint32_t surface;                   // the one on screen, or being sent into
    bool frame_started;                 // part of the frame has been sent into it
    CALayer* image;                     // shows the surfaces, laid out by layoutImage
    uint32_t chosen_pixel_size;         // the config's or the View menu's, 0 for automatic: see pixelSize
    NSEventModifierFlags modifiers;     // the last flagsChanged's
    int32_t mouse_x;                    // the last APP_EVENT_MOUSE_MOVE's
    int32_t mouse_y;
}
@property (nonatomic, strong) CADisplayLink* display_link;
- (void)applySize:(sr_display_t*)display;
- (bool)turn:(sr_display_t*)display;
- (void)layoutImage;
- (void)setPixelSize:(uint32_t)size;
- (float)shownScale;
@end

// The app's delegate, which turns the window's and the app's changes into events, and fires
// frames from the display link.
@interface AppDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@end

static AppDelegate* app_delegate = nil;
static sr_display_t* app_display = NULL;   // the display create_display made, and its view
static BackbufferView* app_view = nil;

// A frame, unless the app is hidden: the display's new size first, if the window's has
// changed (APP_RESIZE_FOLLOW).
static void run_frame(void)
{
    if (suspended || quitting)
    {
        return;
    }
    if (follow && app_display != NULL)
    {
        [app_view applySize:app_display];
    }
    SR_PROBE_BEGIN(frame);
    app_frame();
    SR_PROBE_END(frame);
    desktop_frame_end();
}

// Ends main()'s wait for events (see pump_events) with an event that only does that.
static void wake_main_loop(void)
{
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}

@implementation AppDelegate

// Command-Q, the Dock's Quit and the window's close button ask the app, which quits with
// platform_quit (which wakes main()).
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender
{
    SR_UNUSED(sender);
    desktop_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
    return NSTerminateCancel;
}

- (BOOL)windowShouldClose:(NSWindow*)sender
{
    SR_UNUSED(sender);
    desktop_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
    return NO;
}

// Minimised or hidden: no frames until it's back, but for a snapshot's or a recording's.
static void set_suspended(bool hidden)
{
    if (taking_frames || hidden == suspended) { return; }
    suspended = hidden;
    desktop_event(&(app_event_t){ .type = hidden ? APP_EVENT_SUSPENDED : APP_EVENT_RESUMED });
    wake_main_loop();
}

- (void)windowDidMiniaturize:(NSNotification*)notification
{
    SR_UNUSED(notification);
    set_suspended(true);
}

- (void)windowDidDeminiaturize:(NSNotification*)notification
{
    SR_UNUSED(notification);
    set_suspended(false);
}

- (void)applicationDidHide:(NSNotification*)notification
{
    SR_UNUSED(notification);
    set_suspended(true);
}

- (void)applicationDidUnhide:(NSNotification*)notification
{
    SR_UNUSED(notification);
    set_suspended(app_view.window.isMiniaturized);
}

// Whether the window fills the screen changes after its size does (see fillsScreen).
- (void)windowDidEnterFullScreen:(NSNotification*)notification
{
    SR_UNUSED(notification);
    [app_view layoutImage];
}

- (void)windowDidExitFullScreen:(NSNotification*)notification
{
    SR_UNUSED(notification);
    [app_view layoutImage];
}

- (void)windowDidResize:(NSNotification*)notification
{
    SR_UNUSED(notification);
    [app_view layoutImage];
}

- (void)windowDidBecomeKey:(NSNotification*)notification
{
    SR_UNUSED(notification);
    focused = true;
    if (started)
    {
        desktop_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
    }
}

// Keys that go up in another window never reach this one: the app lets go of them.
- (void)windowDidResignKey:(NSNotification*)notification
{
    SR_UNUSED(notification);
    focused = false;
    if (started)
    {
        desktop_event(&(app_event_t){ .type = APP_EVENT_UNFOCUSED });
    }
}

- (void)tick:(CADisplayLink*)link
{
    SR_UNUSED(link);
    // While the window is being resized AppKit runs a loop of its own, and main()'s waits
    // until it ends; keep drawing from here meanwhile.
    if ([[[NSRunLoop currentRunLoop] currentMode] isEqualToString:NSEventTrackingRunLoopMode])
    {
        run_frame();
        return;
    }
    if (vsync && !frame_due)
    {
        frame_due = true;
        wake_main_loop();
    }
}

@end

@implementation BackbufferView

- (instancetype)initWithWidth:(uint32_t)w height:(uint32_t)h
{
    self = [super initWithFrame:NSMakeRect(0, 0, w, h)];
    if (self == nil)
    {
        return nil;
    }
    width = w;
    height = h;
    [self createSurfacesWidth:w height:h];

    chosen_pixel_size = MACOS_DEFAULT_PIXEL_SIZE;    // create_display sets the config's

    self.wantsLayer = YES;
    self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
    self.layer.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
    image = [CALayer layer];
    image.contentsGravity = kCAGravityResize;
    image.magnificationFilter = kCAFilterNearest;
    image.minificationFilter = kCAFilterLinear;
    [self.layer addSublayer:image];
    [self layoutImage];

    // Moves over the view, while its window is key. The window's acceptsMouseMovedEvents would give
    // it moves anywhere on the screen, behind other windows too, and an app that draws only after an
    // event would draw at each.
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                       options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                                         owner:self
                                                      userInfo:nil]];
    return self;
}

- (CGFloat)backingScale
{
    return self.window != nil ? self.window.backingScaleFactor : [NSScreen mainScreen].backingScaleFactor;
}

// How many screen pixels across each backbuffer pixel takes on the display the window is on.
- (uint32_t)pixelSize
{
    return desktop_pixel_size(chosen_pixel_size, (float)[self backingScale]);
}

// Whether the window fills the screen (full screen, or zoomed), so that the pixel size scales
// the image within it rather than resizing it (see choosePixelSize).
- (bool)fillsScreen
{
    NSWindow* window = self.window;
    return window != nil && ((window.styleMask & NSWindowStyleMaskFullScreen) != 0 || window.isZoomed);
}

// Places the image (see desktop_layout), in the view's screen pixels: with APP_RESIZE_FIXED, at
// no more than the pixel size while the window fills the screen.
- (void)layoutImage
{
    const CGFloat backing = [self backingScale];
    const NSSize size = self.bounds.size;
    const uint32_t pixel_size = [self pixelSize];
    desktop_layout(&layout, (uint32_t)(size.width * backing + 0.5), (uint32_t)(size.height * backing + 0.5), width, height, pixel_size, follow, [self fillsScreen] ? pixel_size : 0);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    image.frame = NSMakeRect(layout.shown_x / backing, layout.shown_y / backing, layout.shown_width / backing, layout.shown_height / backing);
    [CATransaction commit];
}

- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    [self layoutImage];
}

// Also when the window moves to a display of another scale, which changes the automatic pixel
// size: the window keeps its size in points, so with APP_RESIZE_FOLLOW the backbuffer keeps its
// size too.
- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    [self layoutImage];
}

// The window's content size for the pixel size, in points.
- (NSSize)contentSize
{
    const CGFloat backing = [self backingScale];
    const uint32_t pixel_size = [self pixelSize];
    return NSMakeSize(width * pixel_size / backing, height * pixel_size / backing);
}

// Sizes the window for the pixel size, or the largest that fits on its screen
// (desktop_window_size), keeping its top left corner where it is, within the screen.
- (void)fitWindow
{
    NSWindow* window = self.window;
    NSScreen* screen = window.screen != nil ? window.screen : [NSScreen mainScreen];
    const CGFloat backing = [self backingScale];
    const NSSize frame = [window frameRectForContentRect:NSZeroRect].size;
    const NSSize visible = screen.visibleFrame.size;
    uint32_t content_width, content_height;
    desktop_window_size(width, height, [self pixelSize], (uint32_t)((visible.width - frame.width) * backing), (uint32_t)((visible.height - frame.height) * backing), &content_width, &content_height);
    NSRect content = [window contentRectForFrameRect:window.frame];
    const NSSize size = NSMakeSize(content_width / backing, content_height / backing);
    content.origin.y += content.size.height - size.height;
    content.size = size;
    [window setFrame:[window constrainFrameRect:[window frameRectForContentRect:content] toScreen:window.screen] display:YES];
}

// How many screen pixels across each backbuffer pixel is shown as (see layoutImage).
- (float)shownScale
{
    return layout.scale;
}

// The pixel size to start with (create_display), before the window is sized for it.
- (void)setPixelSize:(uint32_t)size
{
    chosen_pixel_size = size;
    [self layoutImage];
}

// The View menu's pixel sizes (see create_menu), by their tags. With APP_RESIZE_FIXED this
// sizes the window for the pixel size, unless the window fills the screen: that it keeps, and
// shows the image at the pixel size (or less, if that doesn't fit), centred.
- (void)choosePixelSize:(NSMenuItem*)item
{
    chosen_pixel_size = (uint32_t)item.tag;
    if (follow || [self fillsScreen])
    {
        [self layoutImage];
    }
    else
    {
        [self fitWindow];
    }
}

- (BOOL)validateMenuItem:(NSMenuItem*)item
{
    if (item.action == @selector(choosePixelSize:))
    {
        item.state = (uint32_t)item.tag == chosen_pixel_size ? NSControlStateValueOn : NSControlStateValueOff;
    }
    return YES;
}

- (void)dealloc
{
    for (uint32_t i = 0; i < VIEW_SURFACES; ++i)
    {
        CFRelease(surfaces[i]);
    }
}

// (Re)creates the surfaces at a size, BGRA ('BGRA', kCVPixelFormatType_32BGRA), in sRGB, as
// the backbuffer's colours are.
- (void)createSurfacesWidth:(uint32_t)w height:(uint32_t)h
{
    NSDictionary* properties = @{
        (id)kIOSurfaceWidth: @(w),
        (id)kIOSurfaceHeight: @(h),
        (id)kIOSurfaceBytesPerElement: @4,
        (id)kIOSurfacePixelFormat: @0x42475241,
    };
    CGColorSpaceRef color_space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CFPropertyListRef color_space_property = CGColorSpaceCopyPropertyList(color_space);
    for (uint32_t i = 0; i < VIEW_SURFACES; ++i)
    {
        if (surfaces[i] != NULL) { CFRelease(surfaces[i]); }
        surfaces[i] = IOSurfaceCreate((__bridge CFDictionaryRef)properties);
        assert(surfaces[i] != NULL);
        IOSurfaceSetValue(surfaces[i], kIOSurfaceColorSpace, color_space_property);
    }
    CFRelease(color_space_property);
    CGColorSpaceRelease(color_space);
    surface_width = w;
    surface_height = h;
    surface = 0;
    frame_started = false;
}

// APP_RESIZE_FOLLOW: gives the display the size layoutImage worked out, if it has changed,
// between frames. The surfaces only grow, to the next multiple of 256 pixels each way, so that
// dragging the window's edge only makes new ones now and then; the layer shows the part of
// them the frame is in.
- (void)applySize:(sr_display_t*)display
{
    if (layout.target_width == width && layout.target_height == height) { return; }
    if (!sr_display_resize(display, (uint16_t)layout.target_width, (uint16_t)layout.target_height)) { return; }
    width = layout.target_width;
    height = layout.target_height;
    if (width > surface_width || height > surface_height)
    {
        [self createSurfacesWidth:desktop_grow(width, surface_width) height:desktop_grow(height, surface_height)];
    }
    desktop_event(&(app_event_t){ .resize = { APP_EVENT_RESIZED, (uint16_t)width, (uint16_t)height } });
}

// platform_set_rotation by 90 or 270 degrees: exchanges the backbuffer's width and height and
// sizes the window for them, unless it fills the screen. With APP_RESIZE_FOLLOW the backbuffer
// then follows the window as ever.
- (bool)turn:(sr_display_t*)display
{
    if (!sr_display_resize(display, (uint16_t)height, (uint16_t)width)) { return false; }
    const uint32_t turned_width = height;
    height = width;
    width = turned_width;
    if (width > surface_width || height > surface_height)
    {
        [self createSurfacesWidth:desktop_grow(width, surface_width) height:desktop_grow(height, surface_height)];
    }
    if (!follow)
    {
        const CGFloat backing = [self backingScale];
        self.window.contentMinSize = NSMakeSize(width * 0.5 / backing, height * 0.5 / backing);
    }
    if ([self fillsScreen])
    {
        [self layoutImage];
    }
    else
    {
        [self fitWindow];
    }
    desktop_event(&(app_event_t){ .resize = { APP_EVENT_RESIZED, (uint16_t)width, (uint16_t)height } });
    return true;
}

// The layer's contents are set as frames are sent, not drawn.
- (BOOL)wantsUpdateLayer
{
    return YES;
}

- (void)updateLayer
{
}

- (void)send:(const sr_pixel_t*)pixels pitch:(int32_t)pitch x:(int16_t)x y:(int16_t)y w:(uint16_t)w h:(uint16_t)h
{
    if (!frame_started)
    {
        // A new frame: the first surface after the one on screen, in turn, that the window
        // server isn't using, or failing that the next one.
        const uint32_t shown = surface;
        surface = (shown + 1) % VIEW_SURFACES;
        for (uint32_t i = 1; i < VIEW_SURFACES; ++i)
        {
            if (!IOSurfaceIsInUse(surfaces[(shown + i) % VIEW_SURFACES]))
            {
                surface = (shown + i) % VIEW_SURFACES;
                break;
            }
        }
        frame_started = true;
    }

    IOSurfaceRef s = surfaces[surface];
    IOSurfaceLock(s, 0, NULL);
    uint8_t* base = (uint8_t*)IOSurfaceGetBaseAddress(s);
    const size_t stride = IOSurfaceGetBytesPerRow(s);
    desktop_convert(base + stride * (uint32_t)y + 4 * (uint32_t)x, stride, pixels, pitch, w, h, 0xff, false);
    IOSurfaceUnlock(s, 0, NULL);
    if (y + h < (int32_t)height)
    {
        return;
    }

    // The frame's last row is in: show it.
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    image.contents = (__bridge id)s;
    image.contentsRect = CGRectMake(0, 0, (CGFloat)width / surface_width, (CGFloat)height / surface_height);
    [CATransaction commit];
    frame_started = false;
}

// Where an event in the view (top down: see isFlipped) falls in the backbuffer (see
// layoutImage).
- (void)eventPoint:(NSEvent*)event x:(int32_t*)x y:(int32_t*)y
{
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    const CGFloat backing = [self backingScale];
    desktop_layout_point(&layout, (float)(point.x * backing), (float)(point.y * backing), x, y);
}

- (BOOL)isFlipped
{
    return YES;
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event
{
    SR_UNUSED(event);
    return YES;
}

// Keys

// The app_key_t of a key, by the character it gives without modifiers, or -1.
static int32_t key_app_key(unichar c)
{
    switch (c)
    {
    case '\r': case NSEnterCharacter: return APP_KEY_ENTER;
    case '\t': case NSBackTabCharacter: return APP_KEY_TAB;
    case NSDeleteCharacter: return APP_KEY_BACKSPACE;
    case NSDeleteFunctionKey: return APP_KEY_DELETE;
    case ' ': return APP_KEY_SPACE;
    case 0x1b: return APP_KEY_ESCAPE;
    case NSLeftArrowFunctionKey: return APP_KEY_LEFT;
    case NSRightArrowFunctionKey: return APP_KEY_RIGHT;
    case NSUpArrowFunctionKey: return APP_KEY_UP;
    case NSDownArrowFunctionKey: return APP_KEY_DOWN;
    case NSHomeFunctionKey: return APP_KEY_HOME;
    case NSEndFunctionKey: return APP_KEY_END;
    case NSPageUpFunctionKey: return APP_KEY_PAGE_UP;
    case NSPageDownFunctionKey: return APP_KEY_PAGE_DOWN;
    default:
        if (c >= 'a' && c <= 'z') { return APP_KEY_A + (c - 'a'); }
        if (c >= 'A' && c <= 'Z') { return APP_KEY_A + (c - 'A'); }
        if (c >= NSF1FunctionKey && c <= NSF12FunctionKey) { return APP_KEY_F1 + (c - NSF1FunctionKey); }
        return -1;
    }
}

// The digit on a key of the main keyboard's number row, by where it is (its virtual key code,
// kVK_ANSI_0 to _9 in Carbon's Events.h), as the character it gives depends on the layout
// (AZERTY's are shifted); or -1.
static int32_t key_digit(unsigned short code)
{
    static const unsigned short codes[10] = { 0x1d, 0x12, 0x13, 0x14, 0x15, 0x17, 0x16, 0x1a, 0x1c, 0x19 };
    for (int32_t digit = 0; digit < 10; ++digit)
    {
        if (codes[digit] == code) { return digit; }
    }
    return -1;
}

- (void)key:(NSEvent*)event down:(bool)down
{
    NSString* keys = event.charactersIgnoringModifiers;
    if (keys.length > 0)
    {
        const int32_t digit = key_digit(event.keyCode);
        const int32_t key = digit >= 0 ? APP_KEY_0 + digit : key_app_key([keys characterAtIndex:0]);
        if (key >= 0)
        {
            desktop_event(&(app_event_t){ .key = { down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, (app_key_t)key, down && event.isARepeat } });
        }
    }

    // What it types, unless it's a shortcut: no control characters, nor the function keys'
    // private-use characters.
    if (!down || (event.modifierFlags & NSEventModifierFlagCommand) != 0)
    {
        return;
    }
    NSString* text = event.characters;
    for (NSUInteger i = 0; i < text.length; ++i)
    {
        uint32_t c = [text characterAtIndex:i];
        if (CFStringIsSurrogateHighCharacter((UniChar)c) && i + 1 < text.length)
        {
            c = (uint32_t)CFStringGetLongCharacterForSurrogatePair((UniChar)c, [text characterAtIndex:++i]);
        }
        if (c >= 0x20 && c != 0x7f && !(c >= 0xf700 && c <= 0xf8ff))
        {
            desktop_event(&(app_event_t){ .text = { APP_EVENT_TEXT, c } });
        }
    }
}

- (void)keyDown:(NSEvent*)event
{
    [self key:event down:true];
}

- (void)keyUp:(NSEvent*)event
{
    [self key:event down:false];
}

- (void)flagsChanged:(NSEvent*)event
{
    const NSEventModifierFlags changed = event.modifierFlags ^ modifiers;
    modifiers = event.modifierFlags;
    if ((changed & NSEventModifierFlagShift) != 0)
    {
        desktop_event(&(app_event_t){ .key = { (modifiers & NSEventModifierFlagShift) != 0 ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, APP_KEY_SHIFT, false } });
    }
    if ((changed & NSEventModifierFlagOption) != 0)
    {
        desktop_event(&(app_event_t){ .key = { (modifiers & NSEventModifierFlagOption) != 0 ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, APP_KEY_ALT, false } });
    }
    if ((changed & NSEventModifierFlagCommand) != 0)
    {
        desktop_event(&(app_event_t){ .key = { (modifiers & NSEventModifierFlagCommand) != 0 ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, APP_KEY_CONTROL, false } });
    }
}

// Mouse

// Tells the app where the mouse is, unless it was told so last. Clicks, scrolls and pinches do it
// too: they reach a window that isn't key, which gets no moves, and an app may take their place
// from the last move.
- (void)moveMouse:(NSEvent*)event
{
    int32_t x, y;
    [self eventPoint:event x:&x y:&y];
    if (x == mouse_x && y == mouse_y) { return; }
    mouse_x = x;
    mouse_y = y;
    desktop_event(&(app_event_t){ .mouse_move = { APP_EVENT_MOUSE_MOVE, x, y } });
}

- (void)mouse:(NSEvent*)event button:(app_mouse_button_t)button down:(bool)down
{
    [self moveMouse:event];
    int32_t x, y;
    [self eventPoint:event x:&x y:&y];
    desktop_event(&(app_event_t){ .mouse_button = { down ? APP_EVENT_MOUSE_DOWN : APP_EVENT_MOUSE_UP, x, y, button, (uint32_t)event.clickCount } });
}

- (void)mouseMoved:(NSEvent*)event { [self moveMouse:event]; }
- (void)mouseEntered:(NSEvent*)event { [self moveMouse:event]; }
// Outside the view, so that what was under the mouse is no longer lit.
- (void)mouseExited:(NSEvent*)event { [self moveMouse:event]; }
- (void)mouseDragged:(NSEvent*)event { [self moveMouse:event]; }
- (void)rightMouseDragged:(NSEvent*)event { [self moveMouse:event]; }
- (void)otherMouseDragged:(NSEvent*)event { [self moveMouse:event]; }
- (void)mouseDown:(NSEvent*)event { [self mouse:event button:APP_MOUSE_LEFT down:true]; }
- (void)mouseUp:(NSEvent*)event { [self mouse:event button:APP_MOUSE_LEFT down:false]; }
- (void)rightMouseDown:(NSEvent*)event { [self mouse:event button:APP_MOUSE_RIGHT down:true]; }
- (void)rightMouseUp:(NSEvent*)event { [self mouse:event button:APP_MOUSE_RIGHT down:false]; }

- (void)otherMouseDown:(NSEvent*)event
{
    if (event.buttonNumber == 2)
    {
        [self mouse:event button:APP_MOUSE_MIDDLE down:true];
    }
}

- (void)otherMouseUp:(NSEvent*)event
{
    if (event.buttonNumber == 2)
    {
        [self mouse:event button:APP_MOUSE_MIDDLE down:false];
    }
}

- (void)scrollWheel:(NSEvent*)event
{
    [self moveMouse:event];
    // In lines: a trackpad's precise deltas are in points, about a tenth of a line (as SDL
    // takes them). AppKit has already turned them for the user's scrolling direction.
    const CGFloat scale = event.hasPreciseScrollingDeltas ? 0.1 : 1.0;
    desktop_event(&(app_event_t){ .scroll = { APP_EVENT_SCROLL, (float)(-event.scrollingDeltaX * scale), (float)(event.scrollingDeltaY * scale) } });
}

- (void)magnifyWithEvent:(NSEvent*)event
{
    [self moveMouse:event];
    // A trackpad's pinch: magnification is the change, a fraction to add to 1. Clamp it, as a
    // fast pinch in can pass -1 and the scale must stay above 0.
    const CGFloat scale = 1.0 + event.magnification;
    desktop_event(&(app_event_t){ .zoom = { APP_EVENT_ZOOM, (float)(scale > 0.01 ? scale : 0.01) } });
}

@end

// The display

static void display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    assert(display != NULL);
    BackbufferView* view = (__bridge BackbufferView*)display->data.ptr;
    assert(view != nil);
    [view send:pixels pitch:pitch x:x y:y w:w h:h];
}

static void display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    BackbufferView* view = (__bridge_transfer BackbufferView*)display->data.ptr;
    assert(view != nil);
    display->data.ptr = NULL;
    [view.display_link invalidate];
    view.display_link = nil;
    [view.window close];
    app_display = NULL;
    app_view = nil;
}

// Makes the window, its view and the display, from the app's config.
static sr_display_t* create_display(const app_config_t* config)
{
    uint32_t width, height;
    desktop_config_size(config, &width, &height);

    BackbufferView* view = [[BackbufferView alloc] initWithWidth:width height:height];
    assert(view != nil);
    [view setPixelSize:config->pixel_size];

    const NSSize size = [view contentSize];
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.width, size.height)
                                                   styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    window.releasedWhenClosed = NO;
    window.title = [NSString stringWithUTF8String:config->title];
    window.contentView = view;
    // Down to half a screen pixel per backbuffer pixel, or with APP_RESIZE_FOLLOW, 160x120
    // points.
    window.contentMinSize = follow ? NSMakeSize(160, 120) : NSMakeSize(width * 0.5 / window.backingScaleFactor, height * 0.5 / window.backingScaleFactor);
    window.delegate = app_delegate;
    [view fitWindow];                   // for the screen it's on, which may not be the main one
    [window center];
    [window makeKeyAndOrderFront:nil];
    [window makeFirstResponder:view];

    view.display_link = [view displayLinkWithTarget:app_delegate selector:@selector(tick:)];
    [view.display_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    sr_display_t* display = sr_display_create((uint16_t)width, (uint16_t)height, config->band_rows, config->allocator, &display_destroy, &display_send, NULL, config->allocator);
    assert(display != NULL);
    // 3D drawn into the display shares its work between the pool's threads.
    display->run = &platform_run_parallel;
    display->run_threads = platform_thread_count();
    display->data.ptr = (__bridge_retained void*)view;
    display->rotation = config->rotation;
    app_display = display;
    app_view = view;
    return display;
}

// Platform

void platform_screen(platform_screen_t* screen)
{
    assert(screen != NULL);
    screen->scale = app_view != nil ? [app_view shownScale] : 1.0f;
    screen->inset_left = 0;
    screen->inset_top = 0;
    screen->inset_right = 0;
    screen->inset_bottom = 0;
    screen->rotation = app_display != NULL ? app_display->rotation : sr_display_rotation_0;
}

bool platform_set_rotation(sr_display_rotation_t rotation)
{
    assert(app_display != NULL);
    const sr_display_rotation_t previous = app_display->rotation;
    // Before the resize event, which may ask platform_screen.
    app_display->rotation = rotation;
    if (desktop_rotation_exchanges(previous, rotation) && ![app_view turn:app_display])
    {
        app_display->rotation = previous;
        return false;
    }
    return true;
}

void platform_quit(void)
{
    quitting = true;
    wake_main_loop();
}

// An activity that keeps the display from sleeping, while platform_keep_screen_on holds it.
static id<NSObject> screen_kept_on = nil;

void platform_keep_screen_on(bool on)
{
    if (on && screen_kept_on == nil)
    {
        screen_kept_on = [[NSProcessInfo processInfo] beginActivityWithOptions:NSActivityIdleDisplaySleepDisabled
                                                                        reason:@"The app keeps the screen on"];
    }
    else if (!on && screen_kept_on != nil)
    {
        [[NSProcessInfo processInfo] endActivity:screen_kept_on];
        screen_kept_on = nil;
    }
}

void platform_clipboard_set(const char* text, uint32_t length)
{
    NSString* string = [[NSString alloc] initWithBytes:text length:length encoding:NSUTF8StringEncoding];
    if (string == nil)
    {
        return;                         // not valid UTF-8
    }
    NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
    [pasteboard clearContents];
    [pasteboard setString:string forType:NSPasteboardTypeString];
}

// The text is the autoreleased string's, which lives until main()'s loop empties its pool
// after app_frame returns.
const char* platform_clipboard_get(uint32_t* length)
{
    assert(length != NULL);
    *length = 0;
    NSString* string = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
    const char* text = string.UTF8String;
    if (text == NULL)
    {
        return NULL;
    }
    *length = (uint32_t)strlen(text);
    return text;
}

// A number in a power source's description: fallback if it isn't there.
static int32_t power_number(CFDictionaryRef description, CFStringRef key, int32_t fallback)
{
    CFNumberRef number = (CFNumberRef)CFDictionaryGetValue(description, key);
    int32_t value = fallback;
    if (number == NULL || CFGetTypeID(number) != CFNumberGetTypeID() || !CFNumberGetValue(number, kCFNumberSInt32Type, &value))
    {
        return fallback;
    }
    return value;
}

// The providing source says AC or battery (or a UPS, taken as a battery); the internal battery,
// if there is one, gives its charge and voltage, and whether it is charging.
bool platform_power(platform_power_t* power)
{
    assert(power != NULL);
    CFTypeRef info = IOPSCopyPowerSourcesInfo();
    if (info == NULL)
    {
        return false;
    }
    CFStringRef providing = IOPSGetProvidingPowerSourceType(info);
    const bool external = providing != NULL && CFStringCompare(providing, CFSTR(kIOPMACPowerKey), 0) == kCFCompareEqualTo;
    int32_t percent = -1;
    int32_t millivolts = 0;
    bool charging = false;
    CFArrayRef sources = IOPSCopyPowerSourcesList(info);
    const CFIndex count = sources != NULL ? CFArrayGetCount(sources) : 0;
    for (CFIndex i = 0; i < count; ++i)
    {
        CFDictionaryRef description = IOPSGetPowerSourceDescription(info, CFArrayGetValueAtIndex(sources, i));
        if (description == NULL) { continue; }
        CFStringRef type = (CFStringRef)CFDictionaryGetValue(description, CFSTR(kIOPSTypeKey));
        if (type == NULL || CFStringCompare(type, CFSTR(kIOPSInternalBatteryType), 0) != kCFCompareEqualTo) { continue; }
        CFBooleanRef present = (CFBooleanRef)CFDictionaryGetValue(description, CFSTR(kIOPSIsPresentKey));
        if (present != NULL && !CFBooleanGetValue(present)) { continue; }
        const int32_t current = power_number(description, CFSTR(kIOPSCurrentCapacityKey), -1);
        const int32_t maximum = power_number(description, CFSTR(kIOPSMaxCapacityKey), 0);
        if (current >= 0 && maximum > 0)
        {
            percent = (current * 100 + maximum / 2) / maximum;
            percent = percent > 100 ? 100 : percent;
        }
        millivolts = power_number(description, CFSTR(kIOPSVoltageKey), 0);
        CFBooleanRef is_charging = (CFBooleanRef)CFDictionaryGetValue(description, CFSTR(kIOPSIsChargingKey));
        charging = is_charging != NULL && CFBooleanGetValue(is_charging);
        break;
    }
    if (sources != NULL) { CFRelease(sources); }
    CFRelease(info);
    power->source = !external ? PLATFORM_POWER_BATTERY : (charging ? PLATFORM_POWER_CHARGING : PLATFORM_POWER_EXTERNAL);
    power->battery_percent = (int8_t)percent;
    power->battery_millivolts = (uint16_t)(millivolts > 0 && millivolts <= UINT16_MAX ? millivolts : 0);
    return true;
}

// Entry point

// Hands the events AppKit has queued to their windows (and so to the view's input, which
// sends the app its events). With the config's vsync it first waits until the display link
// has fired since the last frame, and while the app is hidden it waits for it to come back.
static void pump_events(void)
{
    for (;;)
    {
        const bool wait = ((vsync && !frame_due) || suspended) && !quitting;
        NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:wait ? [NSDate distantFuture] : [NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES];
        if (event == nil)
        {
            break;
        }
        if (event.type != NSEventTypeApplicationDefined)
        {
            [NSApp sendEvent:event];
        }
    }
    frame_due = false;
}

// The menu bar: the app's menu, with Quit (by the app's name, whatever its title), and View,
// with the pixel sizes (which go to the view, as the first responder).
static void create_menu(const char* name)
{
    NSMenu* bar = [[NSMenu alloc] init];

    NSMenuItem* app_item = [[NSMenuItem alloc] init];
    [bar addItem:app_item];
    NSMenu* app_menu = [[NSMenu alloc] init];
    [app_menu addItemWithTitle:[NSString stringWithFormat:@"Quit %@", [NSString stringWithUTF8String:name]] action:@selector(terminate:) keyEquivalent:@"q"];
    app_item.submenu = app_menu;

    NSMenuItem* view_item = [[NSMenuItem alloc] init];
    [bar addItem:view_item];
    NSMenu* view_menu = [[NSMenu alloc] initWithTitle:@"View"];
    for (int32_t size = 0; size <= DESKTOP_PIXEL_SIZE_MAX; ++size)
    {
        NSString* title = size == 0 ? @"Automatic Pixel Size" : [NSString stringWithFormat:@"Pixel Size %d\u00d7", (int)size];
        NSMenuItem* item = [view_menu addItemWithTitle:title action:@selector(choosePixelSize:) keyEquivalent:[NSString stringWithFormat:@"%d", (int)size]];
        item.tag = size;
    }
    view_item.submenu = view_menu;

    NSApp.mainMenu = bar;
}

// The app's folders (desktop_files_init): resources/ in the bundle's Resources, and Application
// Support and Caches each with a folder named by the bundle's identifier (or the app's name,
// outside a bundle), which a sandbox puts in the app's container.
static void files_init(void)
{
    NSBundle* bundle = NSBundle.mainBundle;
    NSString* folder = bundle.bundleIdentifier != nil ? bundle.bundleIdentifier : @(app_name);
    NSFileManager* manager = NSFileManager.defaultManager;
    NSURL* data = [manager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL* cache = [manager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
    NSString* resources = bundle.resourcePath;
    desktop_files_init(resources != nil ? [resources stringByAppendingPathComponent:@"resources"].fileSystemRepresentation : NULL,
                       data != nil ? [data URLByAppendingPathComponent:folder isDirectory:YES].path.fileSystemRepresentation : NULL,
                       cache != nil ? [cache URLByAppendingPathComponent:folder isDirectory:YES].path.fileSystemRepresentation : NULL);
}

int main(int argc, const char* argv[])
{
    desktop_app_name(argv[0], app_name, sizeof(app_name));

    @autoreleasepool
    {
        files_init();
        [NSApplication sharedApplication];
        app_delegate = [[AppDelegate alloc] init];
        NSApp.delegate = app_delegate;
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        app_config_t config;
        desktop_config_init(&config, app_name, MACOS_DEFAULT_WIDTH, MACOS_DEFAULT_HEIGHT, MACOS_DEFAULT_PIXEL_SIZE);
        app_configure(&config);
        desktop_snapshot_size(&config, argc, argv);
        vsync = config.vsync;
        follow = config.resize == APP_RESIZE_FOLLOW;

        create_menu(app_name);
        [NSApp finishLaunching];

        sr_display_t* display = create_display(&config);
        // The display link doesn't fire while the screen is asleep or locked.
        taking_frames = desktop_snapshot(display, &config, argc, argv);
        desktop_trace(argc, argv);
        vsync = vsync && !taking_frames;
        suspended = suspended && !taking_frames;
        app_init(display);
        // The window became key as it was made: the app hears of it now.
        started = true;
        if (focused)
        {
            desktop_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
        }
        [NSApp activate];

        while (!quitting)
        {
            @autoreleasepool
            {
                pump_events();
                run_frame();
            }
        }

        desktop_loop_end();
        app_cleanup();
        sr_display_destroy(display);
    }
    return 0;
}
