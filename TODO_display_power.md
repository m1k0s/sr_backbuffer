# Display power: brightness and idle through platform.h

The design for issue 383: what an app can say about its screen's power, built on
the boards' idle timeout (`IDLE_SECONDS` in `platforms/esp32/src/main_esp32.cpp`), which turns
the panel off after 5 minutes without input and suspends the app.

Why: the boards (the CI's on debian, the Mac's) are always plugged in and show the last demo.
Their AMOLED panels (RM67162, SH8601, CO5300) burn in, the SH8601 runs at full brightness
(`0x51 = 0xFF`), and the loop draws frames flat out with nothing changing.

## Proposed

The idle policy stays in the platform, so that apps don't each keep a timer, but the app sets
it. Brightness is a call, for a settings screen or a dimmer HUD.

```c
// Before: nothing. A board idles after IDLE_SECONDS, a build switch, for every app.

// After:
void app_configure(app_config_t* config)
{
    config->idle_seconds = 300;   // boards: panel off, app suspended; 0, the default, never
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_SUSPENDED: /* stop clocks, save */ break;
    case APP_EVENT_RESUMED:   /* carry on */ break;
    default: break;
    }
}

// Anywhere on the app's thread:
platform_set_brightness(128);     // 0 to 255: false where the platform can't (the desktops)
```

- **Public:** `app_config_t::idle_seconds` and `platform_set_brightness`. Desktops ignore
  `idle_seconds`: the system has its own screen saver.
- **Default 0**, with the test app and the examples setting it, so usage is the same in every
  configuration. `IDLE_SECONDS` stays as the build's override (`tools/board.py` builds with 0).
- **Brightness** is the panel's own register (`0x51`) on the AMOLEDs and the backlight on the
  ST7789 (on or off now: PWM it through LEDC for levels). `lcd_set_brightness` in each driver.
- **Allocation:** none.

## Later, separately

- **A frame cap for boards:** `app_config_t::vsync` is desktop only. While the panel is on and
  nothing changes, the loop still draws flat out. A cap (or the panels' TE pin) would let the
  core idle between frames.
- **Lower CPU clock while idle** (`setCpuFrequencyMhz(80)`): check the USB port stays up.
- **Measure:** the boards' current awake, idle and dark, on a USB power meter.

## Not chosen

- **Deep or light sleep while idle:** both stop the S3's USB Serial/JTAG, so the CI can no
  longer reset and flash the board.
- **Pixel shifting:** moves the whole picture a few pixels now and then. It does little for a UI
  that stays put and fights the safe insets.
- **A USB hub with per-port power (`uhubctl`) on debian:** off between CI jobs costs nothing
  in firmware, but needs a hub it supports, and does nothing for the Mac's boards or a board on
  its battery. Worth it only if the CI boards should be fully off.
