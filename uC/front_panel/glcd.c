/* SPDX-License-Identifier: GPL-2.0-or-later
 * Graphic LCD API, originally Copyright (C) 2002 Pascal Stang,
 * modified by Mikael Larsmark. Rewritten with clipped framebuffer operations.
 */
#include <stdint.h>
#include <string.h>
#include "glcd.h"
#include "fonts.h"
#include "ks0108.h"
#include "pictures.h"

static uint8_t pixels[GLCD_Y_BYTES][GLCD_X_BYTES];
static uint8_t batching;
static uint8_t changed_left[8],changed_right[8];

const uint8_t *glcd_framebuffer(void) { return &pixels[0][0]; }
void glcd_begin_frame(void) { batching = 1; }
void glcd_begin_partial_frame(void)
{
    batching=2;
    memset(changed_left,128,sizeof changed_left);
    memset(changed_right,0,sizeof changed_right);
}
void glcd_end_frame(void)
{
    uint8_t page,changed=0,partial=batching==2;
    batching=0;
    if(!partial) { glcd_update_all(); return; }
    for(page=0;page<8;++page) if(changed_left[page]<changed_right[page]) {
        glcd_update_area(changed_left[page],changed_right[page],page*8u,page*8u+8u);
        changed=1;
    }
    /* Publish one complete software frame, even when the physical LCD failed. */
    if(changed) glcd_ethernet_send_disp();
}

void glcd_update_area(uint8_t x1, uint8_t x2, uint8_t y1, uint8_t y2)
{
    unsigned x, page, last;
    if (batching || !glcd_is_ready() || x1 >= 128 || y1 >= 64 || x1 >= x2 || y1 >= y2) return;
    if (x2 > 128) x2 = 128;
    if (y2 > 64) y2 = 64;
    last = (y2 + 7u) / 8u;
    for (page = y1 / 8u; page < last; ++page) {
        /* Each partial page starts at x1, not at the previous page's x2. */
        glcd_set_address(x1, (uint8_t)page);
        for (x = x1; x < x2; ++x) glcd_data_write(pixels[page][x]);
        if(!glcd_is_ready()) return;
    }
}

void glcd_update(unsigned int top, unsigned int bottom)
{
    if (batching || top >= 64 || top >= bottom) return;
    if (bottom > 64) bottom = 64;
    glcd_update_area(0, 128, (uint8_t)top, (uint8_t)bottom);
    glcd_ethernet_send_disp();
}

void glcd_set_byte(uint8_t x, uint8_t page, uint8_t value)
{
    if (x >= 128 || page >= 8 || pixels[page][x]==value) return;
    pixels[page][x] = value;
    if(batching==2) {
        if(x<changed_left[page]) changed_left[page]=x;
        if(x>=changed_right[page]) changed_right[page]=x+1u;
    }
}

void glcd_set_dot(uint8_t x, uint8_t y, uint8_t mode)
{
    uint8_t mask,value;
    if (x >= 128 || y >= 64) return;
    mask = (uint8_t)(1u << (y & 7u));
    value=pixels[y/8u][x];
    if (mode == GLCD_MODE_SET) value |= mask;
    else if (mode == GLCD_MODE_CLEAR) value &= (uint8_t)~mask;
    else if (mode == GLCD_MODE_XOR) value ^= mask;
    glcd_set_byte(x,y/8u,value);
}

/* Signed intermediates prevent coordinates wrapping onto the opposite edge. */
static void dot(int x, int y)
{
    if (x >= 0 && x < 128 && y >= 0 && y < 64)
        glcd_set_dot((uint8_t)x, (uint8_t)y, GLCD_MODE_SET);
}

/* Fetch the descriptor once per string. Its pointers still refer to the
 * glyph and width tables in flash. */
static uint8_t glyph_index(const struct FONT_DEF *font, uint8_t ch)
{
    if (ch < font->glyph_beg || ch > font->glyph_end) ch = font->glyph_def;
    return (uint8_t)(ch - font->glyph_beg);
}

static uint8_t glyph_width(const struct FONT_DEF *font, uint8_t index)
{
    uint8_t w = font->fixed_width;
    if (!w) w = pgm_read_byte(font->width_table + index);
    if (w > font->store_width * 8u) w = font->store_width * 8u;
    return w;
}

unsigned char glcd_text_width(const char *text, uint8_t font, uint8_t length)
{
    unsigned width = 0, i;
    struct FONT_DEF descriptor;
    if (!text || font >= FONT_COUNT) return 0;
    memcpy_P(&descriptor, &fonts[font], sizeof descriptor);
    for (i = 0; i < length && text[i]; ++i) {
        width += glyph_width(&descriptor, glyph_index(&descriptor, (uint8_t)text[i]));
        if (width >= 128) return 128;
    }
    return (uint8_t)width;
}

void glcd_glyph(uint8_t left, uint8_t top, uint8_t width, uint8_t height,
                const prog_char *glyph, uint8_t store_width)
{
    unsigned x, y;
    if (!glyph || !store_width || left >= 128 || top >= 64) return;
    if (width > store_width * 8u) width = store_width * 8u;
    for (y = 0; y < height && top + y < 64; ++y) {
        for (x = 0; x < width && left + x < 128; ++x) {
            uint8_t value = pgm_read_byte(glyph + y * store_width + x / 8u);
            glcd_set_dot((uint8_t)(left + x), (uint8_t)(top + y),
                         (value & (0x80u >> (x & 7u))) ? GLCD_MODE_SET : GLCD_MODE_CLEAR);
        }
    }
}

void glcd_text(uint8_t left, uint8_t top, uint8_t font, char *text, uint8_t length)
{
    unsigned x = left, i;
    struct FONT_DEF descriptor;
    if (!text || font >= FONT_COUNT || top >= 64) return;
    memcpy_P(&descriptor, &fonts[font], sizeof descriptor);
    for (i = 0; i < length && text[i] && x < 128; ++i) {
        uint8_t index = glyph_index(&descriptor, (uint8_t)text[i]);
        uint8_t width = glyph_width(&descriptor, index);
        const prog_char *glyph = descriptor.glyph_table +
            (unsigned)index * descriptor.store_width * descriptor.glyph_height;
        glcd_glyph((uint8_t)x, top, width, descriptor.glyph_height, glyph, descriptor.store_width);
        x += width;
    }
}

/* Clear/update rectangles use half-open bounds; invert/line retain the legacy
 * inclusive endpoint contract. All loops use wide counters, including x2=255. */
void glcd_clear_area(uint8_t x1, uint8_t x2, uint8_t y1, uint8_t y2)
{
    unsigned x, y;
    if (x2 > 128) x2 = 128;
    if (y2 > 64) y2 = 64;
    for (y = y1; y < y2; ++y)
        for (x = x1; x < x2; ++x) glcd_set_dot((uint8_t)x, (uint8_t)y, GLCD_MODE_CLEAR);
}

void glcd_invert_area(uint8_t x1, uint8_t x2, uint8_t y1, uint8_t y2)
{
    unsigned x, y;
    if (x2 > 127) x2 = 127;
    if (y2 > 63) y2 = 63;
    for (y = y1; y <= y2; ++y)
        for (x = x1; x <= x2; ++x) glcd_set_dot((uint8_t)x, (uint8_t)y, GLCD_MODE_XOR);
}

void glcd_line(uint8_t x1, uint8_t x2, uint8_t y)
{
    unsigned x;
    if (x2 > 127) x2 = 127;
    for (x = x1; x <= x2; ++x) glcd_set_dot((uint8_t)x, y, GLCD_MODE_SET);
}

void glcd_rectangle(uint8_t x, uint8_t y, uint8_t height, uint8_t width)
{
    int i;
    if (!height || !width) return;
    for (i = 0; i < height; ++i) { dot(x, y + i); dot(x + width - 1, y + i); }
    for (i = 0; i < width; ++i) { dot(x + i, y); dot(x + i, y + height - 1); }
}

void glcd_circle(uint8_t cx, uint8_t cy, uint8_t radius)
{
    int x = 0, y = radius, decision = 3 - 2 * (int)radius;
    while (x <= y) {
        dot(cx+x,cy+y); dot(cx+x,cy-y); dot(cx-x,cy+y); dot(cx-x,cy-y);
        dot(cx+y,cy+x); dot(cx+y,cy-x); dot(cx-y,cy+x); dot(cx-y,cy-x);
        if (decision < 0) decision += 4*x + 6;
        else { decision += 4*(x-y) + 10; --y; }
        ++x;
    }
}

void glcd_invert(void)
{
    unsigned x, y;
    for (y = 0; y < 8; ++y) for (x = 0; x < 128; ++x) glcd_set_byte(x,y,pixels[y][x]^0xffu);
}

void glcd_clear(void)
{
    uint8_t x,page;
    if(batching!=2) { memset(pixels,0,sizeof pixels); return; }
    for(page=0;page<8;++page) for(x=0;x<128;++x) glcd_set_byte(x,page,0);
}

void glcd_print_picture(void)
{
    unsigned i;
    for (i = 0; i < sizeof(pixels); ++i)
        glcd_set_byte(i%128u,i/128u,(uint8_t)~pgm_read_byte(openASC_logo + i));
    glcd_update_all();
}
