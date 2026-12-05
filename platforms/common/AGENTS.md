# platforms/common

`app.h` and `platform.h`: the interface between every app and every platform.

Documented in the headers. Everything runs on one thread, and everything that happens reaches
the app as an `app_event_t`; state that changes all the time (`platform_screen`,
`platform_motion`) the app asks for when it needs it. A platform reports touches as touches,
never as mouse events.
