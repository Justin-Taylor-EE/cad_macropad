#ifndef SSD1306_H
#define SSD1306_H

#include <stdbool.h>
#include <stdint.h>

#define OLED_WIDTH  128
#define OLED_HEIGHT 32

// Initialises I2C1 and the display. Returns false if nothing answers at 0x3C/0x3D.
bool oled_init(void);
bool oled_present(void);

void oled_clear(void);
void oled_pixel(int x, int y, bool on);
void oled_rect(int x, int y, int w, int h, bool fill);
// 5x7 font in a 6x8 cell; returns the x after the text.
int  oled_text(int x, int y, const char* s);

// Marks the frame for sending; oled_task() then streams it out one page per call,
// so the main loop (and USB) is never blocked for a whole frame.
void oled_show(void);
void oled_task(void);
bool oled_busy(void);

#endif
