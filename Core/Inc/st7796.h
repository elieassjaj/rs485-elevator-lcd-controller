#ifndef ST7796_H
#define ST7796_H

#include "main.h"

/* ---- ST7796 commands used in this minimal driver ---- */
#define ST7796_SWRESET   0x01   /* Software reset */
#define ST7796_SLPOUT    0x11   /* Sleep out (wake up panel) */
#define ST7796_NORON     0x13   /* Normal display mode on */
#define ST7796_INVON     0x20   /* Display inversion on */
#define ST7796_DISPON    0x29   /* Display on */
#define ST7796_CASET     0x2A   /* Column address set */
#define ST7796_RASET     0x2B   /* Row address set */
#define ST7796_RAMWR     0x2C   /* Memory write (pixel data follows) */
#define ST7796_MADCTL    0x36   /* Memory access control (orientation/color order) */
#define ST7796_COLMOD    0x3A   /* Interface pixel format */

/* Panel resolution - adjust if your module reports a different size */
#define ST7796_WIDTH     320
#define ST7796_HEIGHT    480

/* Handy RGB565 colors for testing */
#define ST7796_COLOR_BLACK   0x0000
#define ST7796_COLOR_WHITE   0xFFFF
#define ST7796_COLOR_RED     0xF800
#define ST7796_COLOR_GREEN   00a602
#define ST7796_COLOR_BLUE    0x001F

/* Convert 8-bit per channel color to RGB565 at compile time or runtime */
#define ST7796_RGB565(r, g, b) \
    ((uint16_t)((((uint32_t)(r) & 0xF8) << 8) | \
                (((uint32_t)(g) & 0xFC) << 3) | \
                (((uint32_t)(b) & 0xF8) >> 3)))

/* Public API */
void ST7796_Init(void);
void ST7796_SetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void ST7796_FillScreen(uint16_t color565);

/* Generic drawing primitives (added for building simple UIs without LVGL) */
void ST7796_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color565);

/* Draws a filled isosceles triangle used as an up/down arrow.
 * (cx, topY) = horizontal center of the triangle's bounding box, top Y coordinate.
 * width/height = size of the bounding box.
 * pointUp = 1 for an upward-pointing arrow (apex at top), 0 for downward (apex at bottom). */
void ST7796_FillTriangle(uint16_t cx, uint16_t topY, uint16_t width, uint16_t height,
                          uint16_t color565, uint8_t pointUp);

/* ---- Fast DMA pixel-streaming API (used by elevator_display for partial,
 *      hand-rendered tiles without needing a full frame buffer) -----------
 *
 * Usage pattern for pushing an arbitrary (non-solid) block of pixels:
 *
 *   ST7796_SetAddressWindow(x0, y0, x1, y1);   // defines the target rectangle
 *   ST7796_BeginPixelStream();                 // asserts CS, sets DC=data
 *   ST7796_PushPixels(buf1, len1);              // may be called several times
 *   ST7796_PushPixels(buf2, len2);              // (e.g. one call per scan-line
 *                                                //  chunk of a small tile buffer)
 *   ST7796_EndPixelStream();                    // releases CS
 *
 * CS is held low for the whole burst, exactly like the original polling
 * driver did - only the *transport* of each chunk changed (DMA instead of a
 * per-pixel blocking SPI transaction), so it stays compatible with the
 * timing the panel has already proven to accept on this board.
 *
 * `data` must contain 16-bit RGB565 pixels already packed big-endian
 * (high byte first), i.e. exactly the byte order ST7796_FillRect uses
 * internally.
 */
void ST7796_BeginPixelStream(void);
void ST7796_PushPixels(const uint8_t *data, uint16_t size);
void ST7796_EndPixelStream(void);

/* Linear blend between two RGB565 colors. alpha=0 -> bg, alpha=255 -> fg. */
uint16_t ST7796_BlendColor565(uint16_t fg, uint16_t bg, uint8_t alpha);

#endif /* ST7796_H */
