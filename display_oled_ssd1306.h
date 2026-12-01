#ifndef DISPLAY_OLED_SSD1306_H
#define DISPLAY_OLED_SSD1306_H

#include <stdint.h>
#include <stdbool.h>

void display_oled_init(void);
void display_oled_clear_buffer(void);
void display_oled_clear(void);
void display_oled_set_cursor(uint8_t x, uint8_t y);
void display_oled_print(const char* str);
void display_oled_update(void);
void display_oled_power(bool on);
bool display_oled_presente(void);            // OLED respondeu nos comandos de inicializacao
uint32_t display_oled_falhas_i2c(void);       // falhas de I2C acumuladas

#endif