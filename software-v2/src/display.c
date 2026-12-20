#include "display.h"
#include <stdbool.h>

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"
#include <limits.h>


#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 240

#define PIN_SCK 18
#define PIN_MOSI 19
#define PIN_CS 17
#define PIN_RST 20
#define PIN_DC 21
#define SPI_SPEED_HZ 62500000u
#define SAVINGS_THRESHOLD 80
#define MAX_DIRTY_RECTS 8

static uint16_t framebuffer[DISPLAY_WIDTH * DISPLAY_HEIGHT];
static bool initialized = false;

static const uint8_t font8x8_basic[128][8] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0000 (nul)
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0001
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0002
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0003
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0004
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0005
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0006
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0007
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0008
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0009
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+000A
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+000B
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+000C
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+000D
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+000E
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+000F
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0010
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0011
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0012
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0013
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0014
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0015
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0016
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0017
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0018
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0019
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+001A
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+001B
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+001C
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+001D
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+001E
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+001F
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0020 (space)
    { 0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00},   // U+0021 (!)
    { 0x36, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0022 (")
    { 0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00},   // U+0023 (#)
    { 0x0C, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x0C, 0x00},   // U+0024 ($)
    { 0x00, 0x63, 0x33, 0x18, 0x0C, 0x66, 0x63, 0x00},   // U+0025 (%)
    { 0x1C, 0x36, 0x1C, 0x6E, 0x3B, 0x33, 0x6E, 0x00},   // U+0026 (&)
    { 0x06, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0027 (')
    { 0x18, 0x0C, 0x06, 0x06, 0x06, 0x0C, 0x18, 0x00},   // U+0028 (()
    { 0x06, 0x0C, 0x18, 0x18, 0x18, 0x0C, 0x06, 0x00},   // U+0029 ())
    { 0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00},   // U+002A (*)
    { 0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00, 0x00},   // U+002B (+)
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x06},   // U+002C (,)
    { 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00},   // U+002D (-)
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00},   // U+002E (.)
    { 0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x01, 0x00},   // U+002F (/)
    { 0x3E, 0x63, 0x73, 0x7B, 0x6F, 0x67, 0x3E, 0x00},   // U+0030 (0)
    { 0x0C, 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x00},   // U+0031 (1)
    { 0x1E, 0x33, 0x30, 0x1C, 0x06, 0x33, 0x3F, 0x00},   // U+0032 (2)
    { 0x1E, 0x33, 0x30, 0x1C, 0x30, 0x33, 0x1E, 0x00},   // U+0033 (3)
    { 0x38, 0x3C, 0x36, 0x33, 0x7F, 0x30, 0x78, 0x00},   // U+0034 (4)
    { 0x3F, 0x03, 0x1F, 0x30, 0x30, 0x33, 0x1E, 0x00},   // U+0035 (5)
    { 0x1C, 0x06, 0x03, 0x1F, 0x33, 0x33, 0x1E, 0x00},   // U+0036 (6)
    { 0x3F, 0x33, 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x00},   // U+0037 (7)
    { 0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E, 0x00},   // U+0038 (8)
    { 0x1E, 0x33, 0x33, 0x3E, 0x30, 0x18, 0x0E, 0x00},   // U+0039 (9)
    { 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x00},   // U+003A (:)
    { 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x06},   // U+003B (;)
    { 0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18, 0x00},   // U+003C (<)
    { 0x00, 0x00, 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x00},   // U+003D (=)
    { 0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00},   // U+003E (>)
    { 0x1E, 0x33, 0x30, 0x18, 0x0C, 0x00, 0x0C, 0x00},   // U+003F (?)
    { 0x3E, 0x63, 0x7B, 0x7B, 0x7B, 0x03, 0x1E, 0x00},   // U+0040 (@)
    { 0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00},   // U+0041 (A)
    { 0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00},   // U+0042 (B)
    { 0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00},   // U+0043 (C)
    { 0x1F, 0x36, 0x66, 0x66, 0x66, 0x36, 0x1F, 0x00},   // U+0044 (D)
    { 0x7F, 0x46, 0x16, 0x1E, 0x16, 0x46, 0x7F, 0x00},   // U+0045 (E)
    { 0x7F, 0x46, 0x16, 0x1E, 0x16, 0x06, 0x0F, 0x00},   // U+0046 (F)
    { 0x3C, 0x66, 0x03, 0x03, 0x73, 0x66, 0x7C, 0x00},   // U+0047 (G)
    { 0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33, 0x00},   // U+0048 (H)
    { 0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},   // U+0049 (I)
    { 0x78, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E, 0x00},   // U+004A (J)
    { 0x67, 0x66, 0x36, 0x1E, 0x36, 0x66, 0x67, 0x00},   // U+004B (K)
    { 0x0F, 0x06, 0x06, 0x06, 0x46, 0x66, 0x7F, 0x00},   // U+004C (L)
    { 0x63, 0x77, 0x7F, 0x7F, 0x6B, 0x63, 0x63, 0x00},   // U+004D (M)
    { 0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x00},   // U+004E (N)
    { 0x1C, 0x36, 0x63, 0x63, 0x63, 0x36, 0x1C, 0x00},   // U+004F (O)
    { 0x3F, 0x66, 0x66, 0x3E, 0x06, 0x06, 0x0F, 0x00},   // U+0050 (P)
    { 0x1E, 0x33, 0x33, 0x33, 0x3B, 0x1E, 0x38, 0x00},   // U+0051 (Q)
    { 0x3F, 0x66, 0x66, 0x3E, 0x36, 0x66, 0x67, 0x00},   // U+0052 (R)
    { 0x1E, 0x33, 0x07, 0x0E, 0x38, 0x33, 0x1E, 0x00},   // U+0053 (S)
    { 0x3F, 0x2D, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},   // U+0054 (T)
    { 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x3F, 0x00},   // U+0055 (U)
    { 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00},   // U+0056 (V)
    { 0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00},   // U+0057 (W)
    { 0x63, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00},   // U+0058 (X)
    { 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x1E, 0x00},   // U+0059 (Y)
    { 0x7F, 0x63, 0x31, 0x18, 0x4C, 0x66, 0x7F, 0x00},   // U+005A (Z)
    { 0x1E, 0x06, 0x06, 0x06, 0x06, 0x06, 0x1E, 0x00},   // U+005B ([)
    { 0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00},   // U+005C (\)
    { 0x1E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1E, 0x00},   // U+005D (])
    { 0x08, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00, 0x00},   // U+005E (^)
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF},   // U+005F (_)
    { 0x0C, 0x0C, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+0060 (`)
    { 0x00, 0x00, 0x1E, 0x30, 0x3E, 0x33, 0x6E, 0x00},   // U+0061 (a)
    { 0x07, 0x06, 0x06, 0x3E, 0x66, 0x66, 0x3B, 0x00},   // U+0062 (b)
    { 0x00, 0x00, 0x1E, 0x33, 0x03, 0x33, 0x1E, 0x00},   // U+0063 (c)
    { 0x38, 0x30, 0x30, 0x3e, 0x33, 0x33, 0x6E, 0x00},   // U+0064 (d)
    { 0x00, 0x00, 0x1E, 0x33, 0x3f, 0x03, 0x1E, 0x00},   // U+0065 (e)
    { 0x1C, 0x36, 0x06, 0x0f, 0x06, 0x06, 0x0F, 0x00},   // U+0066 (f)
    { 0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x1F},   // U+0067 (g)
    { 0x07, 0x06, 0x36, 0x6E, 0x66, 0x66, 0x67, 0x00},   // U+0068 (h)
    { 0x0C, 0x00, 0x0E, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},   // U+0069 (i)
    { 0x30, 0x00, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E},   // U+006A (j)
    { 0x07, 0x06, 0x66, 0x36, 0x1E, 0x36, 0x67, 0x00},   // U+006B (k)
    { 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},   // U+006C (l)
    { 0x00, 0x00, 0x33, 0x7F, 0x7F, 0x6B, 0x63, 0x00},   // U+006D (m)
    { 0x00, 0x00, 0x1F, 0x33, 0x33, 0x33, 0x33, 0x00},   // U+006E (n)
    { 0x00, 0x00, 0x1E, 0x33, 0x33, 0x33, 0x1E, 0x00},   // U+006F (o)
    { 0x00, 0x00, 0x3B, 0x66, 0x66, 0x3E, 0x06, 0x0F},   // U+0070 (p)
    { 0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x78},   // U+0071 (q)
    { 0x00, 0x00, 0x3B, 0x6E, 0x66, 0x06, 0x0F, 0x00},   // U+0072 (r)
    { 0x00, 0x00, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x00},   // U+0073 (s)
    { 0x08, 0x0C, 0x3E, 0x0C, 0x0C, 0x2C, 0x18, 0x00},   // U+0074 (t)
    { 0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x6E, 0x00},   // U+0075 (u)
    { 0x00, 0x00, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00},   // U+0076 (v)
    { 0x00, 0x00, 0x63, 0x6B, 0x7F, 0x7F, 0x36, 0x00},   // U+0077 (w)
    { 0x00, 0x00, 0x63, 0x36, 0x1C, 0x36, 0x63, 0x00},   // U+0078 (x)
    { 0x00, 0x00, 0x33, 0x33, 0x33, 0x3E, 0x30, 0x1F},   // U+0079 (y)
    { 0x00, 0x00, 0x3F, 0x19, 0x0C, 0x26, 0x3F, 0x00},   // U+007A (z)
    { 0x38, 0x0C, 0x0C, 0x07, 0x0C, 0x0C, 0x38, 0x00},   // U+007B ({)
    { 0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00},   // U+007C (|)
    { 0x07, 0x0C, 0x0C, 0x38, 0x0C, 0x0C, 0x07, 0x00},   // U+007D (})
    { 0x6E, 0x3B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},   // U+007E (~)
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}    // U+007F
};

typedef struct
{
    int16_t x0;
    int16_t y0;
    int16_t x1;
    int16_t y1;
} rect_t;

rect_t dirty_rects[MAX_DIRTY_RECTS];
static uint8_t dirty_rect_count = 0;

int32_t rect_area(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    // since the multiplying unit is 32bit, theres actually no added cpu complexity in making it int32
    int32_t w = x1 - x0;
    int32_t h = y1 - y0;
    return w * h;
}

static void dirty_add(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    // check the most obvious fitting within ones that already exist.
    int8_t fastest_dirty = -1;
    int32_t least_added = INT32_MAX;
    int32_t individualArea = rect_area(x0, y0, x1, y1);
    if (individualArea <= 0) {
        return;
    }
    if (dirty_rect_count == 0)
    {
        dirty_rects[0].x0 = x0;
        dirty_rects[0].y0 = y0;
        dirty_rects[0].x1 = x1;
        dirty_rects[0].y1 = y1;
        dirty_rect_count++;
        return;
    }
    for (int8_t i = 0; i < dirty_rect_count; i++)
    {
        if (x0 >= dirty_rects[i].x0 && y0 >= dirty_rects[i].y0 && x1 <= dirty_rects[i].x1 && y1 <= dirty_rects[i].y1)
        {
            return;
        };
        int16_t lesserX;
        int16_t lesserY;
        int16_t greaterX;
        int16_t greaterY;
        if (x0 <= dirty_rects[i].x0)
        {
            lesserX = x0;
        }
        else
        {
            lesserX = dirty_rects[i].x0;
        }
        if (x1 >= dirty_rects[i].x1)
        {
            greaterX = x1;
        }
        else
        {
            greaterX = dirty_rects[i].x1;
        }
        if (y0 <= dirty_rects[i].y0)
        {
            lesserY = y0;
        }
        else
        {
            lesserY = dirty_rects[i].y0;
        }
        if (y1 >= dirty_rects[i].y1)
        {
            greaterY = y1;
        }
        else
        {
            greaterY = dirty_rects[i].y1;
        }
        int32_t totalArea = rect_area(lesserX, lesserY, greaterX, greaterY);
        int32_t dirty_rect_original_area = rect_area(dirty_rects[i].x0, dirty_rects[i].y0, dirty_rects[i].x1, dirty_rects[i].y1);
        int32_t added_pixels = totalArea - dirty_rect_original_area - individualArea;
        if (added_pixels < least_added)
        {
            least_added = added_pixels;
            fastest_dirty = i;
        }
    }
    if (least_added > SAVINGS_THRESHOLD && dirty_rect_count < MAX_DIRTY_RECTS)
    {
        // add a new dirty rect with the boundary of the new rect
        dirty_rects[dirty_rect_count].x0 = x0;
        dirty_rects[dirty_rect_count].y0 = y0;
        dirty_rects[dirty_rect_count].x1 = x1;
        dirty_rects[dirty_rect_count].y1 = y1;
        dirty_rect_count++;
    }
    else
    {
        // if this runs, EITHER the new rect is close enough to be added to another already
        // dirty rect, OR we're at max capacity, so we're forced to.
        if (fastest_dirty < 0)
        {
            fastest_dirty = 0;
        }
        if (x0 <= dirty_rects[fastest_dirty].x0)
        {
            dirty_rects[fastest_dirty].x0 = x0;
        }
        if (x1 >= dirty_rects[fastest_dirty].x1)
        {
            dirty_rects[fastest_dirty].x1 = x1;
        }
        if (y0 <= dirty_rects[fastest_dirty].y0)
        {
            dirty_rects[fastest_dirty].y0 = y0;
        }
        if (y1 >= dirty_rects[fastest_dirty].y1)
        {
            dirty_rects[fastest_dirty].y1 = y1;
        }
        // we might have expanded the dirty rects, so maybe they overlap now so we should merge them
        // under no circumstances shoudl the same pixel be drawn twice.
        for (int8_t i = 0; i < dirty_rect_count; i++)
        {
            if (i == fastest_dirty)
            {
                continue;
            }
            if (dirty_rects[i].x0 <= dirty_rects[fastest_dirty].x1 && dirty_rects[i].x1 >= dirty_rects[fastest_dirty].x0 && dirty_rects[i].y0 <= dirty_rects[fastest_dirty].y1 && dirty_rects[i].y1 >= dirty_rects[fastest_dirty].y0)
            {
                // merge them
                if (dirty_rects[i].x0 <= dirty_rects[fastest_dirty].x0)
                {
                    dirty_rects[fastest_dirty].x0 = dirty_rects[i].x0;
                }
                if (dirty_rects[i].x1 >= dirty_rects[fastest_dirty].x1)
                {
                    dirty_rects[fastest_dirty].x1 = dirty_rects[i].x1;
                }
                if (dirty_rects[i].y0 <= dirty_rects[fastest_dirty].y0)
                {
                    dirty_rects[fastest_dirty].y0 = dirty_rects[i].y0;
                }
                if (dirty_rects[i].y1 >= dirty_rects[fastest_dirty].y1)
                {
                    dirty_rects[fastest_dirty].y1 = dirty_rects[i].y1;
                }
                // remove the other rect from the list
                for (int8_t j = i; j + 1 < dirty_rect_count; j++)
                {
                    dirty_rects[j] = dirty_rects[j + 1];
                }
                dirty_rect_count--;
                if (i < fastest_dirty)
                {
                    fastest_dirty--;
                }
                i--;
            }
        }
        // TODO: examine this for efficiency, since it is o(n^2).
        // should be fine as long as MAX_DIRTY_RECTS stays small
    }
}

//stupid little helper functions
//basically here becuase i forget what all the little instructions do
static void begin_write(void)
{
    gpio_put(PIN_CS, 0);
    // sleep_us(1);
}

static void end_write(void)
{
    gpio_put(PIN_CS, 1);
    // sleep_us(1);
}

static void write_command(uint8_t command)
{
    gpio_put(PIN_DC, 0);
    // sleep_us(1);
    spi_write_blocking(spi0, &command, 1);
    // sleep_us(1);
}

static void write_data(const uint8_t *data, size_t length)
{
    gpio_put(PIN_DC, 1);
    // sleep_us(1);
    spi_write_blocking(spi0, data, length);
    // sleep_us(1);
}

static void write_command_with_data(
    uint8_t command,
    const uint8_t *data,
    size_t length)
{
    begin_write();
    write_command(command);
    if (length != 0)
    {
        write_data(data, length);
    }
    end_write();
}



void display_init(void)
{

    gpio_init(PIN_CS);
    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_put(PIN_CS, 1);

    gpio_init(PIN_DC);
    gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_put(PIN_DC, 0);

    gpio_init(PIN_RST);
    gpio_set_dir(PIN_RST, GPIO_OUT);
    gpio_put(PIN_RST, 0);

    sleep_ms(200);

    spi_init(spi0, SPI_SPEED_HZ);
    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);

    gpio_put(PIN_RST, 1);
    sleep_ms(150);

    write_command_with_data(0x01, NULL, 0); // SWRESET
    sleep_ms(150);

    write_command_with_data(0x11, NULL, 0); // SLPOUT
    sleep_ms(120);

    const uint8_t color_mode[] = {0x55};
    write_command_with_data(0x3A, color_mode, sizeof(color_mode)); // RGB565

    const uint8_t madctl[] = {0x00};
    write_command_with_data(0x36, madctl, sizeof(madctl));

    const uint8_t porch[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    write_command_with_data(0xB2, porch, sizeof(porch)); // PORCTRL

    const uint8_t frame_rate[] = {0x0F};
    write_command_with_data(0xC6, frame_rate, sizeof(frame_rate)); // FRCTRL2

    write_command_with_data(0x21, NULL, 0); // INVON
    sleep_ms(10);

    write_command_with_data(0x13, NULL, 0); // NORON
    sleep_ms(10);

    write_command_with_data(0x29, NULL, 0); // DISPON
    sleep_ms(10);

    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
    {
        framebuffer[i] = 0x0000;
    }
    dirty_add(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT); //so that we actually init the screen
    

    initialized = true;
    display_present();
}

void display_fill(uint16_t color)
{
    if (!initialized)
    {
        return;
    }

    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
    {
        framebuffer[i] = color;
    }
    dirty_add(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

void draw_pixel(int x, int y, uint16_t color)
{
    if (!initialized ||
        x < 0 || x >= DISPLAY_WIDTH ||
        y < 0 || y >= DISPLAY_HEIGHT)
    {
        return;
    }

    framebuffer[y * DISPLAY_WIDTH + x] = color;
    dirty_add(x, y, x + 1, y + 1);
}

void draw_rect(int x0, int y0, int x1, int y1, uint16_t color)
{
    if (!initialized)
    {
        return;
    }

    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > DISPLAY_WIDTH)
        x1 = DISPLAY_WIDTH;
    if (y1 > DISPLAY_HEIGHT)
        y1 = DISPLAY_HEIGHT;

    for (int y = y0; y < y1; y++)
    {
        for (int x = x0; x < x1; x++)
        {
            framebuffer[y * DISPLAY_WIDTH + x] = color;
        }
    }
    dirty_add(x0, y0, x1, y1);
}

void draw_image(int x0, int y0, int width, int height, const char *imageName) {
    //image is located in /img/imageName, and is stored in binary rgb565 2 bit per pixel format, with no header or metadata.

}

void draw_text(int x0, int y0, const char *text, uint16_t color) {
    if (!initialized || text == NULL) {
        return;
    }

    int64_t cursor_x = x0;
    int64_t cursor_y = y0;
    int64_t min_x = DISPLAY_WIDTH;
    int64_t min_y = DISPLAY_HEIGHT;
    int64_t max_x = 0;
    int64_t max_y = 0;

    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; p++) {
        if (*p == '\n') {
            cursor_x = x0;
            cursor_y += 8;
            continue;
        }
        if (*p == '\r') {
            continue;
        }

        unsigned int glyph = *p < 128 ? *p : '?';
        int64_t glyph_x0 = cursor_x;
        int64_t glyph_y0 = cursor_y;
        int64_t glyph_x1 = glyph_x0 + 8;
        int64_t glyph_y1 = glyph_y0 + 8;

        if (glyph_x0 < DISPLAY_WIDTH && glyph_x1 > 0 &&
            glyph_y0 < DISPLAY_HEIGHT && glyph_y1 > 0) {
            int64_t clipped_x0 = glyph_x0 > 0 ? glyph_x0 : 0;
            int64_t clipped_y0 = glyph_y0 > 0 ? glyph_y0 : 0;
            int64_t clipped_x1 = glyph_x1 < DISPLAY_WIDTH ? glyph_x1 : DISPLAY_WIDTH;
            int64_t clipped_y1 = glyph_y1 < DISPLAY_HEIGHT ? glyph_y1 : DISPLAY_HEIGHT;

            if (clipped_x0 < min_x) min_x = clipped_x0;
            if (clipped_y0 < min_y) min_y = clipped_y0;
            if (clipped_x1 > max_x) max_x = clipped_x1;
            if (clipped_y1 > max_y) max_y = clipped_y1;

            for (int64_t row = clipped_y0; row < clipped_y1; row++) {
                uint8_t bits = font8x8_basic[glyph][row - glyph_y0];
                for (int64_t col = clipped_x0; col < clipped_x1; col++) {
                    if (bits & (1u << (col - glyph_x0))) {
                        framebuffer[row * DISPLAY_WIDTH + col] = color;
                    }
                }
            }
        }

        cursor_x += 8;
    }

    if (min_x < max_x && min_y < max_y) {
        dirty_add((int)min_x, (int)min_y, (int)max_x, (int)max_y);
    }
}

// static void set_window_and_start_memory_write(void)
// {
//     const uint8_t columns[] = {0x00, 0x00, 0x00, 0xEF};
//     const uint8_t rows[] = {0x00, 0x00, 0x00, 0xEF};

//     begin_write();

//     write_command(0x2A); // CASET
//     write_data(columns, sizeof(columns));

//     write_command(0x2B); // RASET
//     write_data(rows, sizeof(rows));

//     write_command(0x2C); // RAMWR
//     gpio_put(PIN_DC, 1);
//     sleep_us(1);
// }

static void set_dirty_rectangle_and_draw(rect_t rect) {
    uint16_t x_start = (uint16_t)rect.x0;
    uint16_t x_end   = (uint16_t)(rect.x1 - 1);
    uint16_t y_start = (uint16_t)rect.y0;
    uint16_t y_end   = (uint16_t)(rect.y1 - 1);

    const uint8_t columns[] = {
        (uint8_t)(x_start >> 8), (uint8_t)(x_start & 0xFF),
        (uint8_t)(x_end >> 8),   (uint8_t)(x_end & 0xFF),
    };
    const uint8_t rows[] = {
        (uint8_t)(y_start >> 8), (uint8_t)(y_start & 0xFF),
        (uint8_t)(y_end >> 8),   (uint8_t)(y_end & 0xFF),
    };

    begin_write();
    write_command(0x2A); // CASET
    write_data(columns, sizeof(columns));

    write_command(0x2B); // RASET
    write_data(rows, sizeof(rows));

    write_command(0x2C); // RAMWR
    gpio_put(PIN_DC, 1);

    for (int16_t y = rect.y0; y < rect.y1; y++) {
        for (int16_t x = rect.x0; x < rect.x1; x++) {
            uint16_t color = framebuffer[(uint32_t)y * DISPLAY_WIDTH + (uint32_t)x];
            uint8_t bytes[2] = {
                (uint8_t)(color >> 8),
                (uint8_t)(color & 0xFF),
            };
            spi_write_blocking(spi0, bytes, sizeof(bytes));
        }
    }

    end_write();
}


void display_present(void)
{
    if (!initialized)
    {
        return;
    }
    if (dirty_rect_count == 0)
    {
        return;
        // assume this is because nothing is changed
    }

    for (int i = 0; i < dirty_rect_count; i++)
    {
        set_dirty_rectangle_and_draw(dirty_rects[i]);
    }
    //set it for the next frame
    dirty_rect_count = 0;
    

    // // CS is already low, DC is already high.
    // for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
    // {
    //     uint16_t color = framebuffer[i];
    //     uint8_t bytes[] = {
    //         (uint8_t)(color >> 8),
    //         (uint8_t)(color & 0xFF),
    //     };

    //     spi_write_blocking(spi0, bytes, 2);
    // }

    // end_write();
}
