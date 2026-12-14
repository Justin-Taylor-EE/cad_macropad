#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"

// Pin map: checked against hardware/mcu.kicad_sch (STM32F405RGT6, LQFP-64).

// Key matrix, COL2ROW diodes: drive one row low, read columns (pressed = low).
#define ROW_PORT        GPIOC
#define ROW_PINS        (GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3)   // ROW0..3 = PC0..PC3
#define ROW_FIRST_PIN   0
#define COL_PORT        GPIOC
#define COL_PINS        (GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9)   // COL0..3 = PC6..PC9
#define COL_FIRST_PIN   6

// EC11 encoder (10k external pull-ups on A, B and switch)
#define ENC_A_PORT      GPIOA
#define ENC_A_PIN       GPIO_PIN_6       // TIM3_CH1
#define ENC_B_PORT      GPIOA
#define ENC_B_PIN       GPIO_PIN_7       // TIM3_CH2
#define ENC_SW_PORT     GPIOA
#define ENC_SW_PIN      GPIO_PIN_5       // active low

#define PROG_PORT       GPIOC
#define PROG_PIN        GPIO_PIN_13      // active low, 10k pull-up

#define STATUS_LED_PORT GPIOB
#define STATUS_LED_PIN  GPIO_PIN_1       // active high (R2 -> D17 -> GND)

// USB-A host port power switch (TPS2051C)
#define HOST_EN_PORT    GPIOB
#define HOST_EN_PIN     GPIO_PIN_10      // active high, 10k pull-down
#define HOST_FLT_PORT   GPIOB
#define HOST_FLT_PIN    GPIO_PIN_11      // open-drain, active low, 10k pull-up

// OLED on I2C1
#define OLED_I2C        I2C1
#define OLED_SCL_PORT   GPIOB
#define OLED_SCL_PIN    GPIO_PIN_6
#define OLED_SDA_PORT   GPIOB
#define OLED_SDA_PIN    GPIO_PIN_7

// USB: device = OTG_FS (PA11/PA12) = TinyUSB rhport 0,
//      host   = OTG_HS with its internal FS PHY (PB14/PB15) = TinyUSB rhport 1.
#define USB_DEVICE_RHPORT 0
#define USB_HOST_RHPORT   1

typedef enum {
  CLOCK_HSE_PLL,     // 8 MHz crystal -> 168 MHz, USB clock is exact
  CLOCK_HSI_PLL,     // crystal failed: internal RC -> 168 MHz, USB timing is out of spec
} clock_source_t;

clock_source_t board_init(void);
clock_source_t board_clock_source(void);

uint32_t board_millis(void);
void board_delay_us(uint32_t us);

void board_led(bool on);
void board_host_power(bool on);
bool board_host_power_is_on(void);
bool board_host_fault(void);       // true while the TPS2051C reports over-current / over-temperature

// Reset into the STM32 ROM bootloader (USB DFU on the USB-C port).
void board_reboot_to_dfu(void);
// Call first thing in main(): performs the jump if one was requested.
void board_check_dfu_request(void);

#endif
