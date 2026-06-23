/**
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include <math.h>

#include "pico/stdlib.h"
#include "pico/rand.h"
#include "hardware/pio.h"
#include "hardware/gpio.h"
#include "hardware/interp.h"

#include "st7789_lcd.pio.h"
#include "photo.h"
#include "font.h"
// Tested with the parts that have the height of 240 and 320
#define SCREEN_WIDTH 240
#define SCREEN_HEIGHT 320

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





// Format: cmd length (including cmd byte), post delay in units of 5 ms, then cmd payload
// Note the delays have been shortened a little
static const uint8_t st7789_init_seq[] = {
        1,  20, 0x01,                         // Software reset
        1,  10, 0x11,                         // Exit sleep mode
        2,  2,  0x3a, 0x55,                   // Set colour mode to 16 bit
        2,  0,  0x36, 0x00,                   // Set MADCTL: row then column, refresh is bottom to top ????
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


static void animation1 (PIO pio, uint sm)
{
    int square_size = 1;
    uint16_t colour1 = 0xFFFF; // White
    uint16_t colour2 = 0x0000; // Black

    st7789_start_pixels(pio, sm);
    for (;;) {
        for (int y = 0; y < SCREEN_HEIGHT; ++y) {
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                uint16_t colour = ((x / square_size + y / square_size) % 2 == 0) ? colour1 : colour2;
                st7789_lcd_put(pio, sm, colour >> 8);
                st7789_lcd_put(pio, sm, colour & 0xff);
            }
        }
        square_size += 1;
        if (square_size > 49) break; // Stop after 50 iterations
        sleep_ms(100);
    }

}

static void animation2(PIO pio, uint sm)
{
    st7789_start_pixels(pio, sm);
    int f = 0;
    for (;;) {
        for (int y = 0; y < SCREEN_HEIGHT; ++y) {
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                uint16_t colour = (x * f) ^ (y * f); 
                st7789_lcd_put(pio, sm, colour >> 8);
                st7789_lcd_put(pio, sm, colour & 0xff);
            }
        }
        f++;
        if (f > 255) break; 
        sleep_ms(100);
    }
}



void fillScreen (PIO pio, uint sm, uint16_t colour)
{
    for (int y = 0; y < SCREEN_HEIGHT; ++y) {
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                st7789_lcd_put(pio, sm, colour >> 8);
                st7789_lcd_put(pio, sm, colour & 0xff);
            }
        }
    return;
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

void drawRect(PIO pio, uint sm, uint16_t colour,
     uint16_t startX, uint16_t startY, uint16_t width, uint16_t height) {
    lcd_set_window(pio, sm, startX, startY, startX + width - 1, startY + height - 1);
    st7789_start_pixels(pio, sm);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            st7789_lcd_put(pio, sm, colour >> 8);
            st7789_lcd_put(pio, sm, colour & 0xff);
        }
    }
    lcd_reset_window(pio, sm);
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
    for (;;)
{    animation1(pio, sm);
    // animation2(pio, sm);
    fillScreen(pio, sm , 0x0000);
    // textWrite(pio, sm, "Salam", 10, 10 , 0x3432, 0x2144);
    sleep_ms(400);
    fillScreen(pio, sm , 0x0F00);
    sleep_ms(433);
    fillScreen(pio, sm , 0x00FF);
    sleep_ms(272);
    fillScreen(pio, sm , 0x0000);
    for (size_t i = 0; i < 10; i++)
    {
            drawRect(pio, sm, 0x4FF0 + i,
     get_rand_32() % 321, get_rand_32() % 241, i + 20, 20 + i );
     sleep_ms(231);
    }
    

}

    
}