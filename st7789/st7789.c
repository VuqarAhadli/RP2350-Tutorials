/**
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include <math.h>
#include <stdlib.h>

#include "pico/stdlib.h"
#include "pico/rand.h"
#include "hardware/pio.h"
#include "hardware/gpio.h"
#include "hardware/interp.h"

#include "st7789_lcd.pio.h"
#include "photo.h"
#include "font.h"


// Tested with the parts that have the height of 240 and 320
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240

// #define IMAGE_SIZE 256
// #define LOG_IMAGE_SIZE 8

#define PIN_DIN 19
#define PIN_CLK 18
#define PIN_CS 17
#define PIN_DC 26
#define PIN_RESET 20
#define PIN_BL 5

#define SERIAL_CLK_DIV 1.f

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

uint16_t fb0 [SCREEN_WIDTH * SCREEN_HEIGHT];

/**  
  * ST7789 init sequence 
  */
//
// | 0x01            |  Software reset                               
// | 0x11            |  Exit sleep mode 
// | 0x3a 0x55       |  Set colour mode to 16 bit
// | 0x36 0x00       |  Set MADCTL
// | 0x2a 0x00 0x00  |  CASET
// | 0x2b 0x00 0x00  |  RASET
// | 0x13            |  Normal display on, then 10 ms delay
// | 0x29            |  Main screen turn on, then wait 500 ms
// | 0x20            |  INVOFF
// | 0               |  Terminates the list
/** 
  *
  * Notice: INVOFF (0x20) is not a part of the main init sequence. 
  * However, some ST7789s (like mine) power up with inversion on.
  * Sending the INVOFF command as part of the init sequence fixes this.
  * 
  */


/**
 *      90 deg Rotation   0xA0
 *     270 deg Rotation   0x70
 */



// Format: cmd length (including cmd byte), post delay in units of 5 ms, then cmd payload
// Note the delays have been shortened a little
static const uint8_t st7789_init_seq[] = {
        1,  20, 0x01,                         // Software reset
        1,  10, 0x11,                         // Exit sleep mode
        2,  2,  0x3a, 0x55,                   // Set colour mode to 16 bit

        2,  0,  0x36, 0xA0,
        5,  0,  0x2a, 0x00, 0x00, SCREEN_WIDTH  >> 8, SCREEN_WIDTH  & 0xff,   // CASET: column addresses
        5,  0,  0x2b, 0x00, 0x00, SCREEN_HEIGHT >> 8, SCREEN_HEIGHT & 0xff,   // RASET: row addresses
        1,  2,  0x13,                         // Normal display on, then 10 ms delay
        1,  2,  0x29,                         // Main screen turn on, then wait 500 ms
        1,  2,  0x20,                         // Inversion off, then 10 ms delay (some ST7789s initialise with inversion on. Like mines.)
        0                                     // Terminate list
};

static inline void lcd_set_dc_cs(bool dc, bool cs) {
    sleep_us(1);
    gpio_put_masked((1u << PIN_DC) | (1u << PIN_CS), !!dc << PIN_DC | !!cs << PIN_CS);
    sleep_us(1);
}

static inline void lcd_write_cmd(PIO pio, uint sm, const uint8_t *cmd, size_t count) {
    st7789_lcd_wait_idle(pio, sm);
    lcd_set_dc_cs(0, 0);
    st7789_lcd_put(pio, sm, *cmd++);
    if (count >= 2) {
        st7789_lcd_wait_idle(pio, sm);
        lcd_set_dc_cs(1, 0);
        for (size_t i = 0; i < count - 1; ++i)
            st7789_lcd_put(pio, sm, *cmd++);
    }
    st7789_lcd_wait_idle(pio, sm);
    lcd_set_dc_cs(1, 1);
}

static inline void lcd_init(PIO pio, uint sm, const uint8_t *init_seq) {
    const uint8_t *cmd = init_seq;
    while (*cmd) {
        lcd_write_cmd(pio, sm, cmd + 2, *cmd);
        sleep_ms(*(cmd + 1) * 5);
        cmd += *cmd + 2;
    }
}

static inline void st7789_start_pixels(PIO pio, uint sm) {
    uint8_t cmd = 0x2c; // RAMWR
    lcd_write_cmd(pio, sm, &cmd, 1);
    lcd_set_dc_cs(1, 0);
}





void lcd_set_window(PIO pio, uint sm, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t caset[] = {0x2a, x0 >> 8, x0 & 0xff, x1 >> 8, x1 & 0xff};
    uint8_t raset[] = {0x2b, y0 >> 8, y0 & 0xff, y1 >> 8, y1 & 0xff};
    lcd_write_cmd(pio, sm, caset, 5);
    lcd_write_cmd(pio, sm, raset, 5);
}

void lcd_reset_window(PIO pio, uint sm) {
    lcd_set_window(pio, sm, 0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1);
}

// void drawPixel(PIO pio, uint sm, uint16_t x, uint16_t y, uint16_t colour)
// {
//     lcd_set_window(pio,sm,x,y,x,y);
//     st7789_start_pixels(pio, sm);

//     st7789_lcd_put(pio, sm, colour >> 8);
//     st7789_lcd_put(pio, sm, colour & 0xff);
//     lcd_reset_window(pio, sm);
//     return;
// }

// void fillScreen (PIO pio, uint sm, uint16_t colour)
// {
//     lcd_reset_window(pio, sm);
//     st7789_start_pixels(pio, sm);

//     for (int y = 0; y < SCREEN_HEIGHT; ++y) {
//             for (int x = 0; x < SCREEN_WIDTH; ++x) {
//                 st7789_lcd_put(pio, sm, colour >> 8);
//                 st7789_lcd_put(pio, sm, colour & 0xff);
//             }
//         }
//     return;
// }



// void drawRect(PIO pio, uint sm, uint16_t colour,
//      uint16_t startX, uint16_t startY, uint16_t width, uint16_t height) {
//     lcd_set_window(pio, sm, startX, startY, startX + width - 1, startY + height - 1);
//     st7789_start_pixels(pio, sm);
//     for (int y = 0; y < height; ++y) {
//         for (int x = 0; x < width; ++x) {
//             st7789_lcd_put(pio, sm, colour >> 8);
//             st7789_lcd_put(pio, sm, colour & 0xff);
//         }
//     }
//     lcd_reset_window(pio, sm);
// }





void drawBuffer(PIO pio, uint sm)
{
    lcd_reset_window(pio,sm);
    st7789_start_pixels(pio, sm);
    
    for(int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
    {
        st7789_lcd_put(pio, sm, fb0[i] >> 8);
        st7789_lcd_put(pio, sm, fb0[i] & 0xff);
    }
}

void clearBuffer()
{
    for(int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
    {
        fb0[i] = 0x0;
    }  
}

void fillScreen(uint16_t colour, PIO pio, uint sm)
{
    for (int i = 0; i < SCREEN_HEIGHT * SCREEN_WIDTH; ++i)
    {
        fb0[i] = colour;
    }
    drawBuffer(pio, sm);
}

void drawPixel(uint16_t x, uint16_t y, uint16_t colour)
{
    if(x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    fb0[y * SCREEN_WIDTH + x] = colour;
}

void drawLine(int x0, int y0, int x1, int y1, uint16_t colour)
{
    int dx = abs(x1 - x0);
    int dy = -abs(y1 - y0);

    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    
    int err = dx + dy;

    while (1)
    {
        drawPixel(x0,y0,colour);

        if (x0 == x1 && y0 == y1) break;

        int e2 = 2 * err;

        if (e2 >= dy)
        {
            err += dy;
            x0 += sx;
        }

        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }

    }

}    




void drawCirclePoints(int xc, int yc, int x, int y, uint16_t colour)
{
    drawPixel(xc + x, yc + y, colour);
    drawPixel(xc - x, yc + y, colour);
    drawPixel(xc + x, yc - y, colour);
    drawPixel(xc - x, yc - y, colour);

    drawPixel(xc + y, yc + x, colour);
    drawPixel(xc - y, yc + x, colour);
    drawPixel(xc + y, yc - x, colour);
    drawPixel(xc - y, yc - x, colour);
}


void drawCircle(int xc, int yc, int r, uint16_t colour)
{
    int x = 0;
    int y = r;
    int d = 1 - r;

    drawCirclePoints(xc, yc, x, y, colour);

    while (x < y)
    {
        x++;

        if (d < 0)
        {
            d += 2 * x + 1;
        }
        else
        {
            y--;
            d += 2 * (x - y) + 1;
        }

        drawCirclePoints(xc, yc, x, y, colour);
    }
}

void fillRect(uint16_t x0, uint16_t y0, uint16_t w, uint16_t h, uint16_t colour)
{
    for (int y = y0; y < y0 + h; ++y)
    {
        if (y < 0 || y >= SCREEN_HEIGHT) continue;
        for (int x = x0; x < x0 + w; ++x)
        {
            if (x < 0 || x >= SCREEN_WIDTH) continue;
            drawPixel(x, y, colour);
        }
    }
}


uint16_t rainbow565()
{
    static uint16_t hue = 0;
    hue = (hue + 1) % 1536;   

    uint8_t r, g, b;
    uint8_t x = hue & 255;

    switch (hue >> 8)
    {
        case 0: 
        r = 255; 
        g = x; 
        b = 0; 
        break; 

        case 1: 
        r = 255 - x;
        g = 255;
        b = 0;
        break; 

        case 2:
        r = 0;
        g = 255;
        b = x;
        break; 

        case 3:
        r = 0;
        g = 255 - x;
        b = 255;
        break; 

        case 4: 
        r = x;
        g = 0;
        b = 255;     
        break; 
        
        default:

        case 5: 
        r = 255;     
        g = 0;       
        b = 255 - x; 
        break; 
    }

    return ((r & 0xF8) << 8) |  ((g & 0xFC) << 3) | ( b >> 3);
}

uint16_t rainbow565Param(uint16_t hue)
{
    
    hue = hue % 1536;

    uint8_t r, g, b;
    uint8_t x = hue & 255;

    switch (hue >> 8)
    {
        case 0: 
        r = 255; 
        g = x; 
        b = 0; 
        break; 

        case 1: 
        r = 255 - x;
        g = 255;
        b = 0;
        break; 

        case 2:
        r = 0;
        g = 255;
        b = x;
        break; 

        case 3:
        r = 0;
        g = 255 - x;
        b = 255;
        break; 

        case 4: 
        r = x;
        g = 0;
        b = 255;     
        break; 
        
        default:

        case 5: 
        r = 255;     
        g = 0;       
        b = 255 - x; 
        break; 
    }

    return ((r & 0xF8) << 8) |  ((g & 0xFC) << 3) | ( b >> 3);
}

void fillRainbowRectDiagonal(uint16_t x0, uint16_t y0, uint16_t w, uint16_t h, uint16_t offset)
{
    for (int y = y0; y < y0 + h; ++y)
    {
        if (y < 0 || y >= SCREEN_HEIGHT) continue;
        for (int x = x0; x < x0 + w; ++x)
        {
            if (x < 0 || x >= SCREEN_WIDTH) continue;
            drawPixel(x, y, rainbow565Param((x + y)*offset));
        }
    }
}

void fillRainbowRectRadial(uint16_t x0, uint16_t y0, uint16_t w, uint16_t h)
{
    for (int y = y0; y < y0 + h; ++y)
    {
        if (y < 0 || y >= SCREEN_HEIGHT) continue;
        for (int x = x0; x < x0 + w; ++x)
        {
            if (x < 0 || x >= SCREEN_WIDTH) continue;
            drawPixel(x, y, rainbow565Param(sqrt((x - x0) * (x - x0) + (y - y0) * (y - y0)) * 3));
        }
    }
}

void drawBitmap(uint16_t x0, uint16_t y0, uint16_t w, uint16_t h, const uint16_t *bitmap)
{
    for (int y = 0; y < h; ++y)
    {
        if (y + y0 < 0 || y + y0 >= SCREEN_HEIGHT) continue;
        for (int x = 0; x < w; ++x)
        {
            if (x + x0 < 0 || x + x0 >= SCREEN_WIDTH) continue;
            drawPixel(x + x0, y + y0, bitmap[y * w + x]);
        }
    }
}




int main() {
    stdio_init_all();

    PIO pio = pio0;
    uint sm = 0;
    uint offset = pio_add_program(pio, &st7789_lcd_program);
    st7789_lcd_program_init(pio, sm, offset, PIN_DIN, PIN_CLK, SERIAL_CLK_DIV);

    gpio_init(PIN_CS);
    gpio_init(PIN_DC);
    gpio_init(PIN_RESET);
    gpio_init(PIN_BL);
    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_set_dir(PIN_RESET, GPIO_OUT);
    gpio_set_dir(PIN_BL, GPIO_OUT);

    gpio_put(PIN_CS, 1);
    gpio_put(PIN_RESET, 1);
    lcd_init(pio, sm, st7789_init_seq);
    gpio_put(PIN_BL, 1);



    // st7789_start_pixels(pio, sm);
    // for (int y = 0; y < SCREEN_HEIGHT; ++y) {
    //     interp0->accum[0] = 0;                 // u starts at column 0
    //     interp0->accum[1] = y << UNIT_LSB;     // v = y
    //     for (int x = 0; x < SCREEN_WIDTH; ++x) {
    //         uint16_t colour = *(uint16_t *) (interp0->pop[2]);
    //         st7789_lcd_put(pio, sm, colour >> 8);
    //         st7789_lcd_put(pio, sm, colour & 0xff);
    //     }
    // }
    clearBuffer();         
    drawBuffer(pio, sm);

    int centreX = 99;
    int dx = 1;
    int centreY = 99;
    int dy = 1;

    int prevCentreY = centreY;
    int prevCentreX = centreX;
    int rad = 50;
    // fillScreen(0x0,pio, sm);
    // for (size_t i = 0; i < 1000; ++i)
    // {
    //     fillRect(centreX, centreY, 17, 40, rainbow565());
    //     sleep_ms(16);
    //     drawBuffer(pio, sm);

    // }
    // clearBuffer(); 
    // drawBuffer(pio, sm);
    // fillRainbowRectRadial(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    // drawBuffer(pio, sm);
    // sleep_ms(5000);

    // for (int k = 1;k < 500;(++k) )
    // {    
    //     // clearBuffer(); 
    //     fillRainbowRectDiagonal(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT,k);
    //     drawBuffer(pio, sm);
    //     k %= 1536;

    // }
    // clearBuffer();
    drawBitmap(0, 0, 320, 240, photo);
    drawBuffer(pio, sm);
    // sleep_ms(10000);
    // clearBuffer();
    // drawBuffer(pio, sm);
    // for(;;)
    // {
    //     drawPixel(get_rand_32() % 320,
    //           get_rand_32() % 240,
    //           0xFFFF);
    //     drawBuffer(pio, sm);
    // }
    for(;;)
    {   
        // drawCircle(prevCentreX, prevCentreY , rad, 0x0);
        drawBitmap(0, 0, 320, 240, photo);
        
        drawBuffer(pio, sm);

        // sleep_ms(16);
        // drawLine(get_rand_32()%320,get_rand_32()%240,get_rand_32()%320,get_rand_32()%240,get_rand_32()%65536);  

        prevCentreY = centreY;
        prevCentreX = centreX;
        
        centreX += dx;
        centreY += dy;

        if ((centreX + rad) >= SCREEN_WIDTH)
        {
            centreX = SCREEN_WIDTH - rad;

            int sX = (get_rand_32() % 199) + 1;
            dx = (dx > 0) ? -sX : sX;
        }
        else if ((centreX - rad) <= 0 )
        {
            centreX = rad;

            int sX = (get_rand_32() % 199) + 1;
            dx = (dx > 0) ? -sX : sX;
        }
        
        if ((centreY + rad) >= SCREEN_HEIGHT)
        {
            centreY = SCREEN_HEIGHT - rad;

            int sY = (get_rand_32() % 199) + 1;
            dy = (dy > 0) ? -sY : sY;
        }
        else if ((centreY - rad) <= 0 )
        {
            centreY = rad;

            int sY = (get_rand_32() % 199) + 1;
            dy = (dy > 0) ? -sY : sY;
        }
        for(int i = 0; i < rad; ++i)
        {
            drawCircle(centreX, centreY , rad - i, rainbow565());
        }
        // drawCircle(centreX, centreY , rad, rainbow565());
        drawBuffer(pio, sm);
        //
        // sleep_ms(16);
    }

    
}
