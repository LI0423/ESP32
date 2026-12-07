#include "lcd.h"

/* Test probe: record the last scaled sprite blit so UI tests can assert which
 * character frame was actually drawn. Harmless for other host tests. */
const uint8_t *lcd_stub_last_scaled_sprite;
int lcd_stub_last_scaled_scale;

uint16_t lcd_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    (void)r;
    (void)g;
    (void)b;
    return 0;
}

void lcd_clear(uint16_t color) { (void)color; }

void lcd_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)color;
}

void lcd_set_pixel(int x, int y, uint16_t color)
{
    (void)x;
    (void)y;
    (void)color;
}

void lcd_fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color)
{
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    (void)color;
}

void lcd_fill_ellipse(int cx, int cy, int rx, int ry, uint16_t color)
{
    (void)cx;
    (void)cy;
    (void)rx;
    (void)ry;
    (void)color;
}

void lcd_draw_arc(int cx, int cy, int r, int a0, int a1, uint16_t color)
{
    (void)cx;
    (void)cy;
    (void)r;
    (void)a0;
    (void)a1;
    (void)color;
}

void lcd_blit_indexed(int dst_x, int dst_y, int w, int h,
                      const uint8_t *indices,
                      const uint16_t *palette, int palette_len,
                      uint8_t transparent_index)
{
    (void)dst_x;
    (void)dst_y;
    (void)w;
    (void)h;
    (void)indices;
    (void)palette;
    (void)palette_len;
    (void)transparent_index;
}

void lcd_blit_indexed_scaled(int anchor_cx, int anchor_bottom_y,
                             int src_w, int src_h,
                             int scale_x_pct, int scale_y_pct,
                             const uint8_t *indices,
                             const uint16_t *palette, int palette_len,
                             uint8_t transparent_index)
{
    (void)anchor_cx;
    (void)anchor_bottom_y;
    (void)src_w;
    (void)src_h;
    (void)scale_y_pct;
    (void)palette;
    (void)palette_len;
    (void)transparent_index;
    lcd_stub_last_scaled_sprite = indices;
    lcd_stub_last_scaled_scale = scale_x_pct;
}

void lcd_flush(void) {}
