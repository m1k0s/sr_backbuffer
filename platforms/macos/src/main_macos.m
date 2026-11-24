// The macOS platform layer for an app (app.h; src/app.cpp is the test app), on AppKit alone:
// the entry point and its loop, a window whose view shows the display's frames, and events
// (app_event): keyboard and mouse input, and the window's and app's lifecycle (resized,
// minimised or hidden, focus, quit requested). The clock and the thread pool are
// platforms/posix/platform_posix.c's.
//
// main() asks the app how it wants its display (app_configure), makes the window and the
// display from that and gives it to the app (app_init), then runs the loop itself, as the
// ESP32's loop() does: it takes the events AppKit has queued (with the config's vsync,
// waiting until the view's display link has fired since the last frame), then has the app
// draw a frame (app_frame). The display (sr_display_create) sends each frame,
// or each band of it, into an IOSurface of 32-bit pixels (converted from 565 ones unless the
// build is SR_PIXEL_888), and once its last row is in, a layer in the view shows that surface.
// The surface goes to the window server as it is: a CGImage was copied when the layer was
// given it, which took 2.6 ms of a frame on an M3 Pro (1280x720), against 0.45 ms to convert
// it from 565.
//
// The pixel size (the config's, then the View menu's Command-1 to 4) is how many screen
// pixels across each backbuffer pixel takes. The config's resize picks what resizing the window
// does:
// - APP_RESIZE_FIXED: the backbuffer keeps its size, and the layer shows it at the largest
//   whole number of screen pixels per pixel that fits the window (or smoothly down, if even 1
//   doesn't), centred, so its pixels are square and evenly sized; the pixel size sizes the
//   window.
// - APP_RESIZE_FOLLOW: the backbuffer takes the window's size divided by the pixel size
//   (sr_display_resize, between frames), shown at the pixel size; the pixel size changes the
//   backbuffer's size, not the window's.
#import <Cocoa/Cocoa.h>
#import <IOSurface/IOSurface.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "app.h"
#include "platform.h"
#include "config.h"

static bool vsync = true;               // the config's: wait for the display link before each frame
static bool follow = false;             // the config's resize is APP_RESIZE_FOLLOW
static bool quitting = false;           // the app called platform_quit
static bool suspended = false;          // the window is minimised or the app hidden: no frames
static bool frame_due = false;          // the display link has fired since the last frame

// Converts a row of the backbuffer's pixels to the surfaces' (BGRA in memory: 0xAARRGGBB as
// little-endian 32-bit pixels), opaque. 565 channels are widened by repeating their top bits,
// so that white stays white.
static void convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width)
{
    for (uint32_t i = 0; i < width; ++i)
    {
#if defined(SR_PIXEL_888)
        out[i] = 0xff000000u | in[i];
#else
        const uint32_t p = SR_PIXEL_FIX_BYTE_ORDER(in[i]);
        const uint32_t r = (p >> 11) & 0x1f;
        const uint32_t g = (p >> 5) & 0x3f;
        const uint32_t b = p & 0x1f;
        out[i] = 0xff000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#endif
    }
}

// How many surfaces a view cycles through. The window server holds on to a surface for a
// while after the layer is given the next: on an M3 Pro at 120 Hz, with three, all those not
// on screen were still in use at the start of 1% of frames drawn in step with the refresh and
// 15% of frames drawn as fast as they could be; with four, never.
#define VIEW_SURFACES 4

// The display's view, which is also its data (sr_display_t::data). Each frame goes into a
// surface the window server isn't using, so that it never shows a frame half drawn.
// v rounded down, and to the nearest whole number (halves away from zero), as floor and round
// do, without libm.
static CGFloat floor_whole(CGFloat v)
{
    const CGFloat i = (CGFloat)(int64_t)v;
    return v < i ? i - 1 : i;
}

static CGFloat round_whole(CGFloat v)
{
    return v < 0 ? -floor_whole(0.5 - v) : floor_whole(v + 0.5);
}

@interface BackbufferView : NSView <NSMenuItemValidation>
{
    uint32_t width;                     // the backbuffer's size
    uint32_t height;
    uint32_t target_width;              // the size it should have (APP_RESIZE_FOLLOW), from layoutImage
    uint32_t target_height;
    IOSurfaceRef surfaces[VIEW_SURFACES];
    uint32_t surface_width;             // the surfaces' size: at least the backbuffer's
    uint32_t surface_height;
    uint32_t surface;                   // the one on screen, or being sent into
    bool frame_started;                 // part of the frame has been sent into it
    CALayer* image;                     // shows the surfaces, laid out by layoutImage
    NSRect image_rect;                  // where, in the view's points (top down)
    uint32_t pixel_size;                // screen pixels per backbuffer pixel the window was sized for
    NSEventModifierFlags modifiers;     // the last flagsChanged's
}
@property (nonatomic, strong) CADisplayLink* display_link;
- (void)applySize:(sr_display_t*)display;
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
    app_frame();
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
    app_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
    return NSTerminateCancel;
}

- (BOOL)windowShouldClose:(NSWindow*)sender
{
    SR_UNUSED(sender);
    app_event(&(app_event_t){ .type = APP_EVENT_QUIT_REQUESTED });
    return NO;
}

// Minimised or hidden: no frames until it's back.
static void set_suspended(bool hidden)
{
    if (hidden == suspended) { return; }
    suspended = hidden;
    app_event(&(app_event_t){ .type = hidden ? APP_EVENT_SUSPENDED : APP_EVENT_RESUMED });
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
    app_event(&(app_event_t){ .type = APP_EVENT_FOCUSED });
}

// Keys that go up in another window never reach this one: the app lets go of them.
- (void)windowDidResignKey:(NSNotification*)notification
{
    SR_UNUSED(notification);
    app_event(&(app_event_t){ .type = APP_EVENT_UNFOCUSED });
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
    target_width = w;
    target_height = h;
    [self createSurfacesWidth:w height:h];

    pixel_size = MACOS_DEFAULT_PIXEL_SIZE;   // create_display sets the config's

    self.wantsLayer = YES;
    self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
    self.layer.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
    image = [CALayer layer];
    image.contentsGravity = kCAGravityResize;
    image.magnificationFilter = kCAFilterNearest;
    image.minificationFilter = kCAFilterLinear;
    [self.layer addSublayer:image];
    [self layoutImage];
    return self;
}

- (CGFloat)backingScale
{
    return self.window != nil ? self.window.backingScaleFactor : [NSScreen mainScreen].backingScaleFactor;
}

// Whether the window fills the screen (full screen, or zoomed), so that the pixel size scales
// the image within it rather than resizing it (see choosePixelSize).
- (bool)fillsScreen
{
    NSWindow* window = self.window;
    return window != nil && ((window.styleMask & NSWindowStyleMaskFullScreen) != 0 || window.isZoomed);
}

// Places the image. APP_RESIZE_FIXED: the backbuffer at the largest whole number of screen
// pixels per pixel that fits the view (no more than the pixel size while the window fills the
// screen), or if 1 doesn't, as large as fits. APP_RESIZE_FOLLOW:
// the backbuffer the size that fits the view at the pixel size (see applySize), at the pixel
// size. Either way, centred on whole screen pixels.
- (void)layoutImage
{
    const CGFloat backing = [self backingScale];
    const NSSize size = self.bounds.size;
    CGFloat scale;
    if (follow)
    {
        // At least 16 pixels each way, and a pitch that fits an int16_t (see sr_display_resize).
        const uint32_t max = (1u << 15) / sizeof(uint32_t) - 1;
        const CGFloat w = floor_whole(size.width * backing / pixel_size);
        const CGFloat h = floor_whole(size.height * backing / pixel_size);
        target_width = w < 16 ? 16 : w > max ? max : (uint32_t)w;
        target_height = h < 16 ? 16 : h > max ? max : (uint32_t)h;
        scale = pixel_size;
    }
    else
    {
        const CGFloat fit = MIN(size.width * backing / width, size.height * backing / height);
        scale = fit >= 1.0 ? floor_whole(fit) : fit;
        if (scale > pixel_size && [self fillsScreen])
        {
            scale = pixel_size;
        }
    }
    const CGFloat w = target_width * scale / backing;
    const CGFloat h = target_height * scale / backing;
    image_rect = NSMakeRect(round_whole((size.width - w) * 0.5 * backing) / backing, round_whole((size.height - h) * 0.5 * backing) / backing, w, h);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    image.frame = image_rect;
    [CATransaction commit];
}

- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    [self layoutImage];
}

- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    [self layoutImage];
}

// The window's content size for the pixel size, in points.
- (NSSize)contentSize
{
    const CGFloat backing = [self backingScale];
    return NSMakeSize(width * pixel_size / backing, height * pixel_size / backing);
}

// Sizes the window for the pixel size, keeping its top left corner where it is, within the
// screen (which can leave it smaller, at a smaller scale).
- (void)fitWindow
{
    NSWindow* window = self.window;
    NSRect content = [window contentRectForFrameRect:window.frame];
    const NSSize size = [self contentSize];
    content.origin.y += content.size.height - size.height;
    content.size = size;
    [window setFrame:[window constrainFrameRect:[window frameRectForContentRect:content] toScreen:window.screen] display:YES];
}

// How many screen pixels across each backbuffer pixel is shown as (see layoutImage).
- (float)shownScale
{
    return (float)(image_rect.size.width * [self backingScale] / width);
}

// The pixel size to start with (create_display), before the window is sized for it.
- (void)setPixelSize:(uint32_t)size
{
    pixel_size = size;
    [self layoutImage];
}

// The View menu's pixel sizes (see create_menu), by their tags. With APP_RESIZE_FIXED this
// sizes the window for the pixel size, unless the window fills the screen: that it keeps, and
// shows the image at the pixel size (or less, if that doesn't fit), centred.
- (void)choosePixelSize:(NSMenuItem*)item
{
    pixel_size = (uint32_t)item.tag;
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
        item.state = (uint32_t)item.tag == pixel_size ? NSControlStateValueOn : NSControlStateValueOff;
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
    if (target_width == width && target_height == height) { return; }
    if (!sr_display_resize(display, (uint16_t)target_width, (uint16_t)target_height)) { return; }
    width = target_width;
    height = target_height;
    if (width > surface_width || height > surface_height)
    {
        const uint32_t w = width > surface_width ? (width + 255) & ~255u : surface_width;
        const uint32_t h = height > surface_height ? (height + 255) & ~255u : surface_height;
        [self createSurfacesWidth:w height:h];
    }
    app_event(&(app_event_t){ .resize = { APP_EVENT_RESIZED, (uint16_t)width, (uint16_t)height } });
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
    for (int32_t row = 0; row < h; ++row)
    {
        convert_row((uint32_t*)(base + stride * (uint32_t)(y + row)) + x, (const sr_pixel_t*)((const uint8_t*)pixels + (size_t)pitch * (uint32_t)row), w);
    }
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

// Where a point in the view (top down: see isFlipped) falls in the backbuffer (see
// layoutImage).
- (NSPoint)backbufferPoint:(NSPoint)point
{
    return NSMakePoint(floor_whole((point.x - image_rect.origin.x) * width / image_rect.size.width), floor_whole((point.y - image_rect.origin.y) * height / image_rect.size.height));
}

- (NSPoint)eventPoint:(NSEvent*)event
{
    return [self backbufferPoint:[self convertPoint:event.locationInWindow fromView:nil]];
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
            app_event(&(app_event_t){ .key = { down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, (app_key_t)key, down && event.isARepeat } });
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
            app_event(&(app_event_t){ .text = { APP_EVENT_TEXT, c } });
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
        app_event(&(app_event_t){ .key = { (modifiers & NSEventModifierFlagShift) != 0 ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, APP_KEY_SHIFT, false } });
    }
    if ((changed & NSEventModifierFlagOption) != 0)
    {
        app_event(&(app_event_t){ .key = { (modifiers & NSEventModifierFlagOption) != 0 ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, APP_KEY_ALT, false } });
    }
    if ((changed & NSEventModifierFlagCommand) != 0)
    {
        app_event(&(app_event_t){ .key = { (modifiers & NSEventModifierFlagCommand) != 0 ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, APP_KEY_CONTROL, false } });
    }
}

// Mouse

- (void)mouse:(NSEvent*)event button:(app_mouse_button_t)button down:(bool)down
{
    const NSPoint p = [self eventPoint:event];
    app_event(&(app_event_t){ .mouse_button = { down ? APP_EVENT_MOUSE_DOWN : APP_EVENT_MOUSE_UP, (int32_t)p.x, (int32_t)p.y, button, (uint32_t)event.clickCount } });
}

- (void)mouseMoved:(NSEvent*)event
{
    const NSPoint p = [self eventPoint:event];
    app_event(&(app_event_t){ .mouse_move = { APP_EVENT_MOUSE_MOVE, (int32_t)p.x, (int32_t)p.y } });
}

- (void)mouseDragged:(NSEvent*)event { [self mouseMoved:event]; }
- (void)rightMouseDragged:(NSEvent*)event { [self mouseMoved:event]; }
- (void)otherMouseDragged:(NSEvent*)event { [self mouseMoved:event]; }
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
    // In lines: a trackpad's precise deltas are in points, about a tenth of a line (as SDL
    // takes them). AppKit has already turned them for the user's scrolling direction.
    const CGFloat scale = event.hasPreciseScrollingDeltas ? 0.1 : 1.0;
    app_event(&(app_event_t){ .scroll = { APP_EVENT_SCROLL, (float)(-event.scrollingDeltaX * scale), (float)(event.scrollingDeltaY * scale) } });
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
    uint32_t width = config->width;
    uint32_t height = config->height;
    if (config->rotation == sr_display_rotation_90 || config->rotation == sr_display_rotation_270)
    {
        const uint32_t w = width;
        width = height;
        height = w;
    }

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
    window.acceptsMouseMovedEvents = YES;
    window.delegate = app_delegate;
    [view fitWindow];                   // for the screen it's on, which may not be the main one
    [window center];
    [window makeKeyAndOrderFront:nil];
    [window makeFirstResponder:view];

    view.display_link = [view displayLinkWithTarget:app_delegate selector:@selector(tick:)];
    [view.display_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    sr_display_t* display = sr_display_create((uint16_t)width, (uint16_t)height, config->band_rows, config->allocator, &display_destroy, &display_send, NULL, config->allocator);
    assert(display != NULL);
    display->data.ptr = (__bridge_retained void*)view;
    display->rotation = config->rotation;
    app_display = display;
    app_view = view;
    return display;
}

// Platform

void platform_log(const char* text)
{
    fputs(text, stdout);
    fflush(stdout);
}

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

void platform_quit(void)
{
    quitting = true;
    wake_main_loop();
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

// The menu bar: the app's menu, with Quit, and View, with the pixel sizes (which go to the
// view, as the first responder).
static void create_menu(const char* title)
{
    NSMenu* bar = [[NSMenu alloc] init];

    NSMenuItem* app_item = [[NSMenuItem alloc] init];
    [bar addItem:app_item];
    NSMenu* app_menu = [[NSMenu alloc] init];
    [app_menu addItemWithTitle:[NSString stringWithFormat:@"Quit %s", title] action:@selector(terminate:) keyEquivalent:@"q"];
    app_item.submenu = app_menu;

    NSMenuItem* view_item = [[NSMenuItem alloc] init];
    [bar addItem:view_item];
    NSMenu* view_menu = [[NSMenu alloc] initWithTitle:@"View"];
    for (int32_t size = 1; size <= 4; ++size)
    {
        NSMenuItem* item = [view_menu addItemWithTitle:[NSString stringWithFormat:@"Pixel Size %d\u00d7", (int)size] action:@selector(choosePixelSize:) keyEquivalent:[NSString stringWithFormat:@"%d", (int)size]];
        item.tag = size;
    }
    view_item.submenu = view_menu;

    NSApp.mainMenu = bar;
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

int main(int argc, const char* argv[])
{
    SR_UNUSED(argc);
    SR_UNUSED(argv);

    @autoreleasepool
    {
        [NSApplication sharedApplication];
        app_delegate = [[AppDelegate alloc] init];
        NSApp.delegate = app_delegate;
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        app_config_t config;
        config.title = [NSProcessInfo processInfo].processName.UTF8String;
        config.width = MACOS_DEFAULT_WIDTH;
        config.height = MACOS_DEFAULT_HEIGHT;
        config.rotation = sr_display_rotation_0;
        config.band_rows = 0;
        config.pixel_size = MACOS_DEFAULT_PIXEL_SIZE;
        config.resize = APP_RESIZE_FIXED;
        config.vsync = true;
        config.allocator = (sr_allocator_t){ .data = { .ptr = NULL }, .allocate = &default_allocate, .free = &default_free };
        app_configure(&config);
        assert(config.pixel_size >= 1);
        vsync = config.vsync;
        follow = config.resize == APP_RESIZE_FOLLOW;

        create_menu(config.title);
        [NSApp finishLaunching];

        sr_display_t* display = create_display(&config);
        app_init(display);
        [NSApp activate];

        while (!quitting)
        {
            @autoreleasepool
            {
                pump_events();
                run_frame();
            }
        }

        app_cleanup();
        sr_display_destroy(display);
    }
    return 0;
}
