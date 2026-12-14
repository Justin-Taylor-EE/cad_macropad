#include "board.h"
#include "tusb.h"

static clock_source_t s_clock = CLOCK_HSI_PLL;

//--------------------------------------------------------------------+
// Clock: 168 MHz SYSCLK, 48 MHz USB clock
//--------------------------------------------------------------------+

static bool clock_config(uint32_t osc_type, uint32_t pll_source, uint32_t pll_m) {
  RCC_OscInitTypeDef osc = {0};
  osc.OscillatorType = osc_type;
  if (osc_type == RCC_OSCILLATORTYPE_HSE) {
    osc.HSEState = RCC_HSE_ON;
  } else {
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  }
  osc.PLL.PLLState  = RCC_PLL_ON;
  osc.PLL.PLLSource = pll_source;
  osc.PLL.PLLM = pll_m;   // -> 1 MHz PLL input
  osc.PLL.PLLN = 336;     // -> 336 MHz VCO
  osc.PLL.PLLP = RCC_PLLP_DIV2;  // -> 168 MHz SYSCLK
  osc.PLL.PLLQ = 7;       // -> 48 MHz USB
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
    return false;
  }

  RCC_ClkInitTypeDef clk = {0};
  clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;   // 168 MHz
  clk.APB1CLKDivider = RCC_HCLK_DIV4;     // 42 MHz (timers 84 MHz)
  clk.APB2CLKDivider = RCC_HCLK_DIV2;     // 84 MHz
  return HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5) == HAL_OK;
}

static void clock_init(void) {
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  if (clock_config(RCC_OSCILLATORTYPE_HSE, RCC_PLLSOURCE_HSE, HSE_VALUE / 1000000U)) {
    s_clock = CLOCK_HSE_PLL;
    return;
  }

  // Crystal did not start. Fall back to HSI so the board stays testable; the
  // display and log report it. USB needs +/-0.25 % and HSI is only +/-1 %.
  HAL_RCC_DeInit();
  s_clock = CLOCK_HSI_PLL;
  if (!clock_config(RCC_OSCILLATORTYPE_HSI, RCC_PLLSOURCE_HSI, HSI_VALUE / 1000000U)) {
    // Stay on the 16 MHz HSI that the chip boots from.
    HAL_RCC_DeInit();
  }
}

clock_source_t board_clock_source(void) {
  return s_clock;
}

//--------------------------------------------------------------------+
// GPIO
//--------------------------------------------------------------------+

static void gpio_init(void) {
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();

  GPIO_InitTypeDef g = {0};

  // Outputs: set safe levels before switching the pins to output.
  HAL_GPIO_WritePin(STATUS_LED_PORT, STATUS_LED_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(HOST_EN_PORT, HOST_EN_PIN, GPIO_PIN_RESET);
  g.Mode  = GPIO_MODE_OUTPUT_PP;
  g.Pull  = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  g.Pin = STATUS_LED_PIN;
  HAL_GPIO_Init(STATUS_LED_PORT, &g);
  g.Pin = HOST_EN_PIN;
  HAL_GPIO_Init(HOST_EN_PORT, &g);

  // USB host fault: open-drain from the TPS2051C, external pull-up.
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_NOPULL;
  g.Pin  = HOST_FLT_PIN;
  HAL_GPIO_Init(HOST_FLT_PORT, &g);

  // USB device: OTG_FS on PA11/PA12. VBUS (PA9) and ID (PA10) are not wired.
  g.Mode  = GPIO_MODE_AF_PP;
  g.Pull  = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  g.Pin   = GPIO_PIN_11 | GPIO_PIN_12;
  g.Alternate = GPIO_AF10_OTG_FS;
  HAL_GPIO_Init(GPIOA, &g);

  // USB host: OTG_HS internal FS PHY on PB14/PB15. VBUS (PB13) and ID (PB12) are not wired.
  g.Pin = GPIO_PIN_14 | GPIO_PIN_15;
  g.Alternate = GPIO_AF12_OTG_HS_FS;
  HAL_GPIO_Init(GPIOB, &g);

  __HAL_RCC_USB_OTG_FS_CLK_ENABLE();
  __HAL_RCC_USB_OTG_HS_CLK_ENABLE();
  // No ULPI PHY on this board: keep its clock off, also in sleep.
  __HAL_RCC_USB_OTG_HS_ULPI_CLK_DISABLE();
  __HAL_RCC_USB_OTG_HS_ULPI_CLK_SLEEP_DISABLE();
}

//--------------------------------------------------------------------+
// Public
//--------------------------------------------------------------------+

clock_source_t board_init(void) {
  HAL_Init();   // flash prefetch/caches, SysTick 1 ms, NVIC grouping
  clock_init();
  HAL_InitTick(TICK_INT_PRIORITY);  // re-arm SysTick for the new clock

  // Cycle counter for microsecond delays.
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  gpio_init();
  return s_clock;
}

uint32_t board_millis(void) {
  return HAL_GetTick();
}

void board_delay_us(uint32_t us) {
  const uint32_t start = DWT->CYCCNT;
  const uint32_t cycles = us * (SystemCoreClock / 1000000U);
  while ((DWT->CYCCNT - start) < cycles) {
  }
}

void board_led(bool on) {
  HAL_GPIO_WritePin(STATUS_LED_PORT, STATUS_LED_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void board_host_power(bool on) {
  HAL_GPIO_WritePin(HOST_EN_PORT, HOST_EN_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool board_host_power_is_on(void) {
  return HAL_GPIO_ReadPin(HOST_EN_PORT, HOST_EN_PIN) == GPIO_PIN_SET;
}

bool board_host_fault(void) {
  return HAL_GPIO_ReadPin(HOST_FLT_PORT, HOST_FLT_PIN) == GPIO_PIN_RESET;
}

//--------------------------------------------------------------------+
// ROM bootloader (USB DFU)
//--------------------------------------------------------------------+

#define DFU_MAGIC        0xDF00B007u
#define SYSTEM_MEMORY    0x1FFF0000u

static volatile uint32_t s_dfu_request __attribute__((section(".noinit")));

void board_reboot_to_dfu(void) {
  s_dfu_request = DFU_MAGIC;
  NVIC_SystemReset();
}

void board_check_dfu_request(void) {
  if (s_dfu_request != DFU_MAGIC) {
    return;
  }
  s_dfu_request = 0;

  // Fresh out of reset: nothing is configured yet except what SystemInit did.
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_SYSCFG_REMAPMEMORY_SYSTEMFLASH();

  const uint32_t sp = *(volatile uint32_t*) SYSTEM_MEMORY;
  void (*rom_entry)(void) = (void (*)(void))(*(volatile uint32_t*)(SYSTEM_MEMORY + 4));
  __set_MSP(sp);
  rom_entry();
  while (1) {
  }
}

//--------------------------------------------------------------------+
// Interrupts and time hooks
//--------------------------------------------------------------------+

void SysTick_Handler(void) {
  HAL_IncTick();
}

void OTG_FS_IRQHandler(void) {
  tusb_int_handler(USB_DEVICE_RHPORT, true);
}

void OTG_HS_IRQHandler(void) {
  tusb_int_handler(USB_HOST_RHPORT, true);
}

uint32_t tusb_time_millis_api(void) {
  return HAL_GetTick();
}

// Fast blink forever on a crash so it is visible without a debugger.
static void fault_blink(void) {
  __disable_irq();
  RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
  STATUS_LED_PORT->MODER = (STATUS_LED_PORT->MODER & ~(3u << (1 * 2))) | (1u << (1 * 2));
  while (1) {
    STATUS_LED_PORT->ODR ^= STATUS_LED_PIN;
    for (volatile uint32_t i = 0; i < 400000; i++) {
    }
  }
}

void HardFault_Handler(void)  { fault_blink(); }
void MemManage_Handler(void)  { fault_blink(); }
void BusFault_Handler(void)   { fault_blink(); }
void UsageFault_Handler(void) { fault_blink(); }
