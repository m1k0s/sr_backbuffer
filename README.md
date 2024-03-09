An optimised software rasteriser that renders to an offscreen backbuffer.

Initialy put together to explore ESP32 devices coupled with fast DMA-capable displays
(e.g. LILYGO T-Display-S3-AMOLED) that make it possible to update the full framebuffer
of their SPI display at high fps.

The 2D API has been largely driven by enabling support for ![Nuklear](https://github.com/Immediate-Mode-UI/Nuklear)
although arbitrary interpolator triangle rasterisation is also supported.

![ESP32-backbuffer running on the T-Display-S3-AMOLED board](docs/backbuffer.webp)

Assumes https://platformio.org/platformio-ide & VSCode
