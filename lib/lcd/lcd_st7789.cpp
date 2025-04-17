#if defined(LCD_ST7789)

#include <Arduino.h>
#include <driver/spi_master.h>
#include <pgmspace.h>
#include "lcd.h"

#include "sdkconfig.h"

// ST7789 using 8-bit Parallel

#define USER_SETUP_ID 206

#define ST7789_DRIVER
// #define INIT_SEQUENCE_3 // Using this initialisation sequence improves the display image

#define CGRAM_OFFSET
// #define TFT_RGB_ORDER TFT_RGB  // Colour order Red-Green-Blue
#define TFT_RGB_ORDER TFT_BGR // Colour order Blue-Green-Red

#define TFT_INVERSION_ON
// #define TFT_INVERSION_OFF

#define TFT_PARALLEL_8_BIT

#define TFT_WIDTH 170
#define TFT_HEIGHT 320

#define TFT_DC 7
#define TFT_RST 5
#define TFT_CS  6

#define TFT_WR 8
#define TFT_RD 9

#define TFT_D0 39
#define TFT_D1 40
#define TFT_D2 41
#define TFT_D3 42
#define TFT_D4 45
#define TFT_D5 46
#define TFT_D6 47
#define TFT_D7 48

#define TFT_BL 38
#define TFT_BACKLIGHT_ON HIGH

// Identical looking TFT displays may have a different colour ordering in the 16 bit colour
#define TFT_BGR 0   // Colour order Blue-Green-Red
#define TFT_RGB 1   // Colour order Red-Green-Blue

#define  TFT_DRIVER 0x7789

// These are the pins for ESP8266 boards
//      Name   GPIO    NodeMCU      Function
#define PIN_D0  16  // GPIO16       WAKE
#define PIN_D1   5  // GPIO5        User purpose
#define PIN_D2   4  // GPIO4        User purpose
#define PIN_D3   0  // GPIO0        Low on boot means enter FLASH mode
#define PIN_D4   2  // GPIO2        TXD1 (must be high on boot to go to UART0 FLASH mode)
#define PIN_D5  14  // GPIO14       HSCLK
#define PIN_D6  12  // GPIO12       HMISO
#define PIN_D7  13  // GPIO13       HMOSI  RXD2
#define PIN_D8  15  // GPIO15       HCS    TXD0 (must be low on boot to enter UART0 FLASH mode)
#define PIN_D9   3  //              RXD0
#define PIN_D10  1  //              TXD0

#define PIN_MOSI 8  // SD1          FLASH and overlap mode
#define PIN_MISO 7  // SD0
#define PIN_SCLK 6  // CLK
#define PIN_HWCS 0  // D3

#define PIN_D11  9  // SD2
#define PIN_D12 10  // SD4

#define TFT_NOP     0x00
#define TFT_SWRST   0x01

#define TFT_SLPIN   0x10
#define TFT_SLPOUT  0x11
#define TFT_NORON   0x13

#define TFT_INVOFF  0x20
#define TFT_INVON   0x21
#define TFT_DISPOFF 0x28
#define TFT_DISPON  0x29
#define TFT_CASET   0x2A
#define TFT_PASET   0x2B
#define TFT_RAMWR   0x2C
#define TFT_RAMRD   0x2E
#define TFT_MADCTL  0x36
#define TFT_COLMOD  0x3A

// Flags for TFT_MADCTL
#define TFT_MAD_MY  0x80
#define TFT_MAD_MX  0x40
#define TFT_MAD_MV  0x20
#define TFT_MAD_ML  0x10
#define TFT_MAD_RGB 0x00
#define TFT_MAD_BGR 0x08
#define TFT_MAD_MH  0x04
#define TFT_MAD_SS  0x02
#define TFT_MAD_GS  0x01

#define TFT_MAD_COLOR_ORDER TFT_MAD_BGR

// ST7789 specific commands used in init
#define ST7789_NOP			0x00
#define ST7789_SWRESET		0x01
#define ST7789_RDDID		0x04
#define ST7789_RDDST		0x09

#define ST7789_RDDPM		0x0A      // Read display power mode
#define ST7789_RDD_MADCTL	0x0B      // Read display MADCTL
#define ST7789_RDD_COLMOD	0x0C      // Read display pixel format
#define ST7789_RDDIM		0x0D      // Read display image mode
#define ST7789_RDDSM		0x0E      // Read display signal mode
#define ST7789_RDDSR		0x0F      // Read display self-diagnostic result (ST7789V)

#define ST7789_SLPIN		0x10
#define ST7789_SLPOUT		0x11
#define ST7789_PTLON		0x12
#define ST7789_NORON		0x13

#define ST7789_INVOFF		0x20
#define ST7789_INVON		0x21
#define ST7789_GAMSET		0x26      // Gamma set
#define ST7789_DISPOFF		0x28
#define ST7789_DISPON		0x29
#define ST7789_CASET		0x2A
#define ST7789_RASET		0x2B
#define ST7789_RAMWR		0x2C
#define ST7789_RGBSET		0x2D      // Color setting for 4096, 64K and 262K colors
#define ST7789_RAMRD		0x2E

#define ST7789_PTLAR		0x30
#define ST7789_VSCRDEF		0x33      // Vertical scrolling definition (ST7789V)
#define ST7789_TEOFF		0x34      // Tearing effect line off
#define ST7789_TEON			0x35      // Tearing effect line on
#define ST7789_MADCTL		0x36      // Memory data access control
#define ST7789_VSCRSADD		0x37      // Vertical screoll address
#define ST7789_IDMOFF		0x38      // Idle mode off
#define ST7789_IDMON		0x39      // Idle mode on
#define ST7789_RAMWRC		0x3C      // Memory write continue (ST7789V)
#define ST7789_RAMRDC		0x3E      // Memory read continue (ST7789V)
#define ST7789_COLMOD		0x3A

#define ST7789_RAMCTRL		0xB0      // RAM control
#define ST7789_RGBCTRL		0xB1      // RGB control
#define ST7789_PORCTRL		0xB2      // Porch control
#define ST7789_FRCTRL1		0xB3      // Frame rate control
#define ST7789_PARCTRL		0xB5      // Partial mode control
#define ST7789_GCTRL		0xB7      // Gate control
#define ST7789_GTADJ		0xB8      // Gate on timing adjustment
#define ST7789_DGMEN		0xBA      // Digital gamma enable
#define ST7789_VCOMS		0xBB      // VCOMS setting
#define ST7789_LCMCTRL		0xC0      // LCM control
#define ST7789_IDSET		0xC1      // ID setting
#define ST7789_VDVVRHEN		0xC2      // VDV and VRH command enable
#define ST7789_VRHS			0xC3      // VRH set
#define ST7789_VDVSET		0xC4      // VDV setting
#define ST7789_VCMOFSET		0xC5      // VCOMS offset set
#define ST7789_FRCTR2		0xC6      // FR Control 2
#define ST7789_CABCCTRL		0xC7      // CABC control
#define ST7789_REGSEL1		0xC8      // Register value section 1
#define ST7789_REGSEL2		0xCA      // Register value section 2
#define ST7789_PWMFRSEL		0xCC      // PWM frequency selection
#define ST7789_PWCTRL1		0xD0      // Power control 1
#define ST7789_VAPVANEN		0xD2      // Enable VAP/VAN signal output
#define ST7789_CMD2EN		0xDF      // Command 2 enable
#define ST7789_PVGAMCTRL	0xE0      // Positive voltage gamma control
#define ST7789_NVGAMCTRL	0xE1      // Negative voltage gamma control
#define ST7789_DGMLUTR		0xE2      // Digital gamma look-up table for red
#define ST7789_DGMLUTB		0xE3      // Digital gamma look-up table for blue
#define ST7789_GATECTRL		0xE4      // Gate control
#define ST7789_SPI2EN		0xE7      // SPI2 enable
#define ST7789_PWCTRL2		0xE8      // Power control 2
#define ST7789_EQCTRL		0xE9      // Equalize time control
#define ST7789_PROMCTRL		0xEC      // Program control
#define ST7789_PROMEN		0xFA      // Program mode enable
#define ST7789_NVMSET		0xFC      // NVM setting
#define ST7789_PROMACT		0xFE      // Program action

#include "Processors/TFT_eSPI_ESP32_S3.h"
#include "Processors/TFT_eSPI_ESP32_S3.c"

#define TFT_RST_H digitalWrite(TFT_RST, HIGH)
#define TFT_RST_L digitalWrite(TFT_RST, LOW)
#define TFT_CS_H digitalWrite(TFT_CS, HIGH)
#define TFT_CS_L digitalWrite(TFT_CS, LOW)
#define TFT_WR_H digitalWrite(TFT_WR, HIGH)
#define TFT_WR_L digitalWrite(TFT_WR, LOW)
#define TFT_DC_H digitalWrite(TFT_DC, HIGH)
#define TFT_DC_L digitalWrite(TFT_DC, LOW)

void lcd_init(void)
{
    pinMode(TFT_CS, OUTPUT);
    pinMode(TFT_DC, OUTPUT);
    pinMode(TFT_RST, OUTPUT);

    TFT_CS_H;
    TFT_DC_H;
    TFT_RST_H;

    pinMode(TFT_WR, OUTPUT); digitalWrite(TFT_WR, HIGH);
    pinMode(TFT_RD, OUTPUT); digitalWrite(TFT_RD, HIGH);
    pinMode(TFT_D0, OUTPUT); digitalWrite(TFT_D0, HIGH);
    pinMode(TFT_D1, OUTPUT); digitalWrite(TFT_D1, HIGH);
    pinMode(TFT_D2, OUTPUT); digitalWrite(TFT_D2, HIGH);
    pinMode(TFT_D3, OUTPUT); digitalWrite(TFT_D3, HIGH);
    pinMode(TFT_D4, OUTPUT); digitalWrite(TFT_D4, HIGH);
    pinMode(TFT_D5, OUTPUT); digitalWrite(TFT_D5, HIGH);
    pinMode(TFT_D6, OUTPUT); digitalWrite(TFT_D6, HIGH);
    pinMode(TFT_D7, OUTPUT); digitalWrite(TFT_D7, HIGH);

    TFT_CS_H;

    writecommand(0x00); // Put SPI bus in known state for TFT with CS tied low
    TFT_RST_H;
    delay(5);
    TFT_RST_L;
    delay(20);
    TFT_RST_H;

    delay(150); // Wait for reset to complete

    TFT_CS_L;

    {
        writecommand(ST7789_SLPOUT);   // Sleep out
        delay(120);

        writecommand(ST7789_NORON);    // Normal display mode on

        //------------------------------display and color format setting--------------------------------//
        writecommand(ST7789_MADCTL);
        //writedata(0x00);
        writedata(TFT_MAD_COLOR_ORDER);

        // JLX240 display datasheet
        writecommand(0xB6);
        writedata(0x0A);
        writedata(0x82);

        writecommand(ST7789_RAMCTRL);
        writedata(0x00);
        writedata(0xE0); // 5 to 6 bit conversion: r0 = r5, b0 = b5

        writecommand(ST7789_COLMOD);
        writedata(0x55);
        delay(10);

        //--------------------------------ST7789V Frame rate setting----------------------------------//
        writecommand(ST7789_PORCTRL);
        writedata(0x0c);
        writedata(0x0c);
        writedata(0x00);
        writedata(0x33);
        writedata(0x33);

        writecommand(ST7789_GCTRL);      // Voltages: VGH / VGL
        writedata(0x35);

        //---------------------------------ST7789V Power setting--------------------------------------//
        writecommand(ST7789_VCOMS);
        writedata(0x28);		// JLX240 display datasheet

        writecommand(ST7789_LCMCTRL);
        writedata(0x0C);

        writecommand(ST7789_VDVVRHEN);
        writedata(0x01);
        writedata(0xFF);

        writecommand(ST7789_VRHS);       // voltage VRHS
        writedata(0x10);

        writecommand(ST7789_VDVSET);
        writedata(0x20);

        writecommand(ST7789_FRCTR2);
        writedata(0x0f);

        writecommand(ST7789_PWCTRL1);
        writedata(0xa4);
        writedata(0xa1);

        //--------------------------------ST7789V gamma setting---------------------------------------//
        writecommand(ST7789_PVGAMCTRL);
        writedata(0xd0);
        writedata(0x00);
        writedata(0x02);
        writedata(0x07);
        writedata(0x0a);
        writedata(0x28);
        writedata(0x32);
        writedata(0x44);
        writedata(0x42);
        writedata(0x06);
        writedata(0x0e);
        writedata(0x12);
        writedata(0x14);
        writedata(0x17);

        writecommand(ST7789_NVGAMCTRL);
        writedata(0xd0);
        writedata(0x00);
        writedata(0x02);
        writedata(0x07);
        writedata(0x0a);
        writedata(0x28);
        writedata(0x31);
        writedata(0x54);
        writedata(0x47);
        writedata(0x0e);
        writedata(0x1c);
        writedata(0x17);
        writedata(0x1b);
        writedata(0x1e);

        writecommand(ST7789_INVON);

        writecommand(ST7789_CASET);    // Column address set
        writedata(0x00);
        writedata(0x00);
        writedata(0x00);
        writedata(0xEF);    // 239

        writecommand(ST7789_RASET);    // Row address set
        writedata(0x00);
        writedata(0x00);
        writedata(0x01);
        writedata(0x3F);    // 319

        ///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        end_tft_write();
        delay(120);
        begin_tft_write();

        writecommand(ST7789_DISPON);    //Display on
        delay(120);

#ifdef TFT_BL
        // Turn on the back-light LED
        digitalWrite(TFT_BL, HIGH);
        pinMode(TFT_BL, OUTPUT);
#endif
    }

#ifdef TFT_INVERSION_ON
    writecommand(TFT_INVON);
#endif

#ifdef TFT_INVERSION_OFF
    writecommand(TFT_INVOFF);
#endif

    TFT_CS_H;

    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, TFT_BACKLIGHT_ON);
}
 
void lcd_set_rotation(uint8_t r, uint16_t *width, uint16_t *height)
{
    uint8_t dat = TFT_MAD_COLOR_ORDER;

    switch (r)
    {
    case 1: // Landscape (Portrait + 90)
        dat = TFT_MAD_MX | TFT_MAD_MV | dat;
        *width = TFT_HEIGHT;
        *height = TFT_WIDTH;
        break;
    case 2: // Inverted portrait
        dat = TFT_MAD_MX | TFT_MAD_MY | dat;
        *width = TFT_WIDTH;
        *height = TFT_HEIGHT;
        break;
    case 3: // Inverted landscape
        dat = TFT_MAD_MV | TFT_MAD_MY | dat;
        *width = TFT_HEIGHT;
        *height = TFT_WIDTH;
        break;
    default: // Portrait
        *width = TFT_WIDTH;
        *height = TFT_HEIGHT;
        break;
    }

    writecommand(TFT_MADCTL);
    writedata(dat);
}

#endif
