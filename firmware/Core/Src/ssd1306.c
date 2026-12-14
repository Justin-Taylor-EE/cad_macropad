#include "ssd1306.h"
#include "board.h"
#include <string.h>

extern const uint8_t font5x7[95][5];

#define PAGES        (OLED_HEIGHT / 8)
#define I2C_TIMEOUT  5   // ms

static I2C_HandleTypeDef s_i2c;
static uint16_t s_addr;        // 8-bit HAL address, 0 = no display
static uint8_t  s_fb[PAGES][OLED_WIDTH];
static int8_t   s_next_page = -1;   // page being streamed, -1 = idle
static bool     s_pending;          // a newer frame is waiting

static void i2c_init(void) {
  __HAL_RCC_I2C1_CLK_ENABLE();

  GPIO_InitTypeDef g = {0};
  g.Pin = OLED_SCL_PIN | OLED_SDA_PIN;
  g.Mode = GPIO_MODE_AF_OD;
  g.Pull = GPIO_NOPULL;          // 4.7k external pull-ups
  g.Speed = GPIO_SPEED_FREQ_HIGH;
  g.Alternate = GPIO_AF4_I2C1;
  HAL_GPIO_Init(OLED_SCL_PORT, &g);

  s_i2c.Instance = OLED_I2C;
  s_i2c.Init.ClockSpeed = 400000;
  s_i2c.Init.DutyCycle = I2C_DUTYCYCLE_2;
  s_i2c.Init.OwnAddress1 = 0;
  s_i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  s_i2c.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  s_i2c.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  s_i2c.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  HAL_I2C_Init(&s_i2c);
}

static bool cmd(const uint8_t* bytes, uint16_t len) {
  // Control byte 0x00: the rest are commands.
  return HAL_I2C_Mem_Write(&s_i2c, s_addr, 0x00, I2C_MEMADD_SIZE_8BIT, (uint8_t*) bytes, len, I2C_TIMEOUT) == HAL_OK;
}

bool oled_init(void) {
  i2c_init();

  s_addr = 0;
  if (HAL_I2C_IsDeviceReady(&s_i2c, 0x3C << 1, 2, I2C_TIMEOUT) == HAL_OK) {
    s_addr = 0x3C << 1;
  } else if (HAL_I2C_IsDeviceReady(&s_i2c, 0x3D << 1, 2, I2C_TIMEOUT) == HAL_OK) {
    s_addr = 0x3D << 1;
  } else {
    return false;
  }

  // SSD1306 128x32, internal charge pump (typical 0.91" module).
  static const uint8_t init_seq[] = {
    0xAE,             // display off
    0xD5, 0x80,       // clock divide
    0xA8, 0x1F,       // multiplex: 32 rows
    0xD3, 0x00,       // display offset
    0x40,             // start line 0
    0x8D, 0x14,       // charge pump on
    0x20, 0x02,       // page addressing mode
    0xA1,             // segment remap (column 127 -> SEG0)
    0xC8,             // COM scan direction: remapped
    0xDA, 0x02,       // COM pins: sequential, for 32 rows
    0x81, 0x8F,       // contrast
    0xD9, 0xF1,       // pre-charge
    0xDB, 0x40,       // VCOMH deselect
    0xA4,             // display follows RAM
    0xA6,             // normal (not inverted)
    0xAF,             // display on
  };
  if (!cmd(init_seq, sizeof(init_seq))) {
    s_addr = 0;
    return false;
  }

  oled_clear();
  oled_show();
  return true;
}

bool oled_present(void) {
  return s_addr != 0;
}

void oled_clear(void) {
  memset(s_fb, 0, sizeof(s_fb));
}

void oled_pixel(int x, int y, bool on) {
  if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
    return;
  }
  const uint8_t bit = (uint8_t)(1u << (y & 7));
  if (on) {
    s_fb[y >> 3][x] |= bit;
  } else {
    s_fb[y >> 3][x] &= (uint8_t) ~bit;
  }
}

void oled_rect(int x, int y, int w, int h, bool fill) {
  for (int i = 0; i < w; i++) {
    for (int j = 0; j < h; j++) {
      const bool edge = (i == 0 || j == 0 || i == w - 1 || j == h - 1);
      if (fill || edge) {
        oled_pixel(x + i, y + j, true);
      }
    }
  }
}

int oled_text(int x, int y, const char* s) {
  for (; *s; s++) {
    char c = *s;
    if (c < 0x20 || c > 0x7E) {
      c = '?';
    }
    const uint8_t* glyph = font5x7[c - 0x20];
    for (int col = 0; col < 5; col++) {
      for (int row = 0; row < 7; row++) {
        if (glyph[col] & (1u << row)) {
          oled_pixel(x + col, y + row, true);
        }
      }
    }
    x += 6;
  }
  return x;
}

void oled_show(void) {
  if (!s_addr) {
    return;
  }
  if (s_next_page < 0) {
    s_next_page = 0;
  } else {
    s_pending = true;   // finish the current frame first, then send again
  }
}

bool oled_busy(void) {
  return s_next_page >= 0;
}

void oled_task(void) {
  if (!s_addr || s_next_page < 0) {
    return;
  }

  const uint8_t page = (uint8_t) s_next_page;
  const uint8_t addr_cmds[] = {(uint8_t)(0xB0 | page), 0x00, 0x10};  // page, column 0
  bool ok = cmd(addr_cmds, sizeof(addr_cmds));
  // Control byte 0x40: the rest is display data.
  ok = ok && HAL_I2C_Mem_Write(&s_i2c, s_addr, 0x40, I2C_MEMADD_SIZE_8BIT, s_fb[page], OLED_WIDTH, I2C_TIMEOUT) == HAL_OK;
  if (!ok) {
    // Display went away (or the bus is stuck): stop using it until the next oled_init().
    s_addr = 0;
    s_next_page = -1;
    return;
  }

  if (++s_next_page >= PAGES) {
    s_next_page = s_pending ? 0 : -1;
    s_pending = false;
  }
}
