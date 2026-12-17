#include "front_panel/glcd.h"
#include "front_panel/fonts.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned current_x, current_page, writes, addresses, publishes;
static unsigned char physical[8][128];
unsigned char glcd_is_ready(void) { return 1; }
void glcd_set_address(unsigned char x, unsigned char page)
{
    assert(x < 128 && page < 8);
    current_x = x; current_page = page; ++addresses;
}
void glcd_data_write(unsigned char value)
{
    assert(current_x < 128 && current_page < 8);
    physical[current_page][current_x++] = value;
    ++writes;
}
void glcd_ethernet_send_disp(void) { ++publishes; }
static unsigned char pixel(unsigned x, unsigned y)
{ return (glcd_framebuffer()[y/8*128+x] >> (y%8)) & 1u; }

int main(void)
{
    unsigned x, y, f, ch;
    unsigned char before[1024];
    char text[256];
    /* Ethernet details must fit with the menu's four-pixel left margin, even
     * with the widest legal address digits and maximum TCP port. */
    assert(glcd_text_width("IP: 255.255.255.255",FONT_SEVEN_DOT,sizeof "IP: 255.255.255.255"-1)<=124);
    assert(glcd_text_width("GW: 255.255.255.255",FONT_SEVEN_DOT,sizeof "GW: 255.255.255.255"-1)<=124);
    assert(glcd_text_width("Port: 65535",FONT_SEVEN_DOT,11)<=124);
    assert(glcd_text_width("No Ethernet module",FONT_SEVEN_DOT,18)<=124);
    glcd_clear(); glcd_invert();
    /* A non-page-aligned clear must preserve pixels above and below it. */
    glcd_clear_area(3, 5, 6, 11);
    for (y=0;y<64;++y) for (x=0;x<128;++x)
        assert(pixel(x,y) == !(x>=3 && x<5 && y>=6 && y<11));
    memset(physical, 0x55, sizeof physical);
    glcd_update_area(3, 5, 6, 11);
    assert(writes==4 && addresses==2);
    for (y=0;y<8;++y) for (x=0;x<128;++x)
        assert(physical[y][x] == ((x>=3 && x<5 && y<2) ? glcd_framebuffer()[y*128+x] : 0x55));
    writes=addresses=0;
    glcd_update(17, 25);
    assert(writes==256 && addresses==2 && publishes==1);
    writes=addresses=publishes=0;
    glcd_begin_frame(); glcd_update_all(); glcd_update_area(0,128,0,64);
    assert(!writes && !publishes);
    glcd_end_frame(); assert(writes==1024 && publishes==1);
    writes=addresses=publishes=0;
    glcd_begin_partial_frame();
    glcd_set_byte(63,2,glcd_framebuffer()[2*128+63]^1u);
    glcd_set_byte(64,2,glcd_framebuffer()[2*128+64]^2u);
    glcd_set_dot(127,63,GLCD_MODE_XOR);
    glcd_end_frame();
    assert(writes==3 && addresses==2 && publishes==1);
    assert(!memcmp(physical,glcd_framebuffer(),sizeof physical));
    writes=addresses=publishes=0;
    glcd_begin_partial_frame(); glcd_set_byte(63,2,glcd_framebuffer()[2*128+63]); glcd_end_frame();
    assert(!writes && !addresses && !publishes);
    /* Each drawing primitive must participate in partial-frame tracking. */
    glcd_begin_partial_frame(); glcd_clear(); glcd_end_frame();
    assert(!memcmp(physical,glcd_framebuffer(),sizeof physical));
    glcd_begin_partial_frame(); glcd_invert(); glcd_end_frame();
    assert(!memcmp(physical,glcd_framebuffer(),sizeof physical));
    glcd_begin_partial_frame(); glcd_clear_area(63,65,6,11); glcd_text(12,13,FONT_NINE_DOT,"Partial",7); glcd_end_frame();
    assert(!memcmp(physical,glcd_framebuffer(),sizeof physical));
    glcd_begin_partial_frame(); glcd_print_picture(); glcd_end_frame();
    assert(!memcmp(physical,glcd_framebuffer(),sizeof physical));
    memcpy(before,glcd_framebuffer(),sizeof before);
    for (x=128;x<256;++x) {
        glcd_set_byte((unsigned char)x,0,0);
        glcd_set_dot((unsigned char)x,0,GLCD_MODE_SET);
        glcd_text((unsigned char)x,0,FONT_NINE_DOT,"Out",3);
    }
    for (y=64;y<256;++y) glcd_text(0,(unsigned char)y,FONT_NINE_DOT,"Out",3);
    glcd_set_byte(0,8,0); glcd_text(0,0,255,"Bad font",8);
    assert(!memcmp(before,glcd_framebuffer(),sizeof before));
    glcd_clear(); glcd_rectangle(250,250,255,255);
    for (x=0;x<1024;++x) assert(!glcd_framebuffer()[x]);
    glcd_line(0,255,63); glcd_invert_area(0,255,63,255);
    for (x=0;x<1024;++x) assert(!glcd_framebuffer()[x]);
    glcd_invert_area(127,255,63,255); assert(pixel(127,63));
    glcd_clear(); glcd_circle(0,0,3);
    assert(pixel(0,3) && pixel(3,0) && !pixel(127,0));
    memset(text,'W',sizeof text);
    for (f=0;f<FONT_COUNT;++f) {
        assert(glcd_text_width(text,(unsigned char)f,255)==128);
        for (ch=0;ch<256;++ch) {
            text[0]=(char)ch;
            glcd_text(127,63,(unsigned char)f,text,1);
            assert(glcd_text_width(text,(unsigned char)f,1)<=32);
        }
        text[0]=(char)255; glcd_clear(); glcd_text(0,0,(unsigned char)f,text,1);
        memcpy(before,glcd_framebuffer(),sizeof before);
        text[0]=(char)fonts[f].glyph_def; glcd_clear(); glcd_text(0,0,(unsigned char)f,text,1);
        assert(!memcmp(before,glcd_framebuffer(),sizeof before));
        memset(text,'W',sizeof text);
    }
    puts("LCD graphics: fonts/clipping, partial pages, changed-byte spans across controllers, unchanged-frame suppression and single frame commit passed");
    return 0;
}
