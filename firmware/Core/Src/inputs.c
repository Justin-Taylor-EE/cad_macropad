#include "inputs.h"
#include "board.h"

#define SCAN_INTERVAL_MS   1
#define DEBOUNCE_SAMPLES   5      // a change must hold for 5 scans (5 ms)
#define ROW_SETTLE_US      3
#define ENC_COUNTS_PER_DETENT 4   // EC11: one full quadrature cycle per detent

// Buttons share the key debouncer, after the 16 matrix keys.
#define BTN_ENC_SW  (NUM_KEYS + 0)
#define BTN_PROG    (NUM_KEYS + 1)
#define NUM_INPUTS  (NUM_KEYS + 2)

static TIM_HandleTypeDef s_tim3;

static uint32_t s_stable;               // bit i = debounced state (1 = pressed)
static uint8_t  s_count[NUM_INPUTS];    // consecutive samples that disagree with s_stable
static uint32_t s_last_scan;

static uint16_t s_enc_last_raw;
static int32_t  s_enc_accum;            // raw counts not yet turned into detents
static int32_t  s_enc_position;         // detents

#define QUEUE_LEN 32
static input_event_t s_queue[QUEUE_LEN];
static uint8_t s_q_head, s_q_tail;

static void push_event(input_event_type_t type, int16_t value) {
  uint8_t next = (uint8_t)((s_q_head + 1) % QUEUE_LEN);
  if (next == s_q_tail) {
    return;  // full: drop
  }
  s_queue[s_q_head] = (input_event_t){type, value};
  s_q_head = next;
}

bool inputs_next_event(input_event_t* evt) {
  if (s_q_tail == s_q_head) {
    return false;
  }
  *evt = s_queue[s_q_tail];
  s_q_tail = (uint8_t)((s_q_tail + 1) % QUEUE_LEN);
  return true;
}

static void encoder_init(void) {
  __HAL_RCC_TIM3_CLK_ENABLE();

  GPIO_InitTypeDef g = {0};
  g.Pin  = ENC_A_PIN | ENC_B_PIN;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_NOPULL;            // 10k external pull-ups
  g.Speed = GPIO_SPEED_FREQ_LOW;
  g.Alternate = GPIO_AF2_TIM3;
  HAL_GPIO_Init(ENC_A_PORT, &g);

  s_tim3.Instance = TIM3;
  s_tim3.Init.Prescaler = 0;
  s_tim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  s_tim3.Init.Period = 0xFFFF;
  s_tim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV4;   // filter sampling at 84/4 MHz
  s_tim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

  TIM_Encoder_InitTypeDef enc = {0};
  enc.EncoderMode = TIM_ENCODERMODE_TI12;
  enc.IC1Polarity = TIM_ICPOLARITY_RISING;
  enc.IC1Selection = TIM_ICSELECTION_DIRECTTI;
  enc.IC1Prescaler = TIM_ICPSC_DIV1;
  enc.IC1Filter = 0x0F;           // strongest digital filter: mechanical contacts bounce
  enc.IC2Polarity = TIM_ICPOLARITY_RISING;
  enc.IC2Selection = TIM_ICSELECTION_DIRECTTI;
  enc.IC2Prescaler = TIM_ICPSC_DIV1;
  enc.IC2Filter = 0x0F;
  HAL_TIM_Encoder_Init(&s_tim3, &enc);
  HAL_TIM_Encoder_Start(&s_tim3, TIM_CHANNEL_ALL);
  s_enc_last_raw = (uint16_t) __HAL_TIM_GET_COUNTER(&s_tim3);
}

void inputs_init(void) {
  GPIO_InitTypeDef g = {0};

  // Rows: push-pull outputs, idle high.
  HAL_GPIO_WritePin(ROW_PORT, ROW_PINS, GPIO_PIN_SET);
  g.Pin = ROW_PINS;
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(ROW_PORT, &g);

  // Columns: inputs with internal pull-ups (no external resistors on the matrix).
  g.Pin = COL_PINS;
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(COL_PORT, &g);

  // Encoder switch and PROG: external 10k pull-ups.
  g.Pull = GPIO_NOPULL;
  g.Pin = ENC_SW_PIN;
  HAL_GPIO_Init(ENC_SW_PORT, &g);
  g.Pin = PROG_PIN;
  HAL_GPIO_Init(PROG_PORT, &g);

  encoder_init();
  s_last_scan = board_millis();
}

static uint32_t sample_raw(void) {
  uint32_t raw = 0;
  for (int row = 0; row < MATRIX_ROWS; row++) {
    const uint16_t row_pin = (uint16_t)(1u << (ROW_FIRST_PIN + row));
    HAL_GPIO_WritePin(ROW_PORT, row_pin, GPIO_PIN_RESET);
    board_delay_us(ROW_SETTLE_US);
    const uint32_t cols = ~(COL_PORT->IDR >> COL_FIRST_PIN) & 0x0Fu;  // low = pressed
    HAL_GPIO_WritePin(ROW_PORT, row_pin, GPIO_PIN_SET);
    raw |= cols << (row * MATRIX_COLS);
  }
  if (HAL_GPIO_ReadPin(ENC_SW_PORT, ENC_SW_PIN) == GPIO_PIN_RESET) raw |= 1u << BTN_ENC_SW;
  if (HAL_GPIO_ReadPin(PROG_PORT, PROG_PIN) == GPIO_PIN_RESET)     raw |= 1u << BTN_PROG;
  return raw;
}

static void debounce(uint32_t raw) {
  for (int i = 0; i < NUM_INPUTS; i++) {
    const uint32_t bit = 1u << i;
    if ((raw & bit) == (s_stable & bit)) {
      s_count[i] = 0;
      continue;
    }
    if (++s_count[i] < DEBOUNCE_SAMPLES) {
      continue;
    }
    s_count[i] = 0;
    s_stable ^= bit;
    const bool down = (s_stable & bit) != 0;
    if (i < NUM_KEYS) {
      push_event(down ? EVT_KEY_DOWN : EVT_KEY_UP, (int16_t) i);
    } else if (i == BTN_ENC_SW) {
      push_event(down ? EVT_ENC_SW_DOWN : EVT_ENC_SW_UP, 0);
    } else {
      push_event(down ? EVT_PROG_DOWN : EVT_PROG_UP, 0);
    }
  }
}

static void encoder_poll(void) {
  const uint16_t raw = (uint16_t) __HAL_TIM_GET_COUNTER(&s_tim3);
  const int16_t delta = (int16_t)(raw - s_enc_last_raw);   // handles 16-bit wrap
  s_enc_last_raw = raw;
  s_enc_accum += delta;

  int32_t detents = s_enc_accum / ENC_COUNTS_PER_DETENT;
  if (detents != 0) {
    s_enc_accum -= detents * ENC_COUNTS_PER_DETENT;
    s_enc_position += detents;
    push_event(EVT_ENC_TURN, (int16_t) detents);
  }
}

void inputs_task(void) {
  const uint32_t now = board_millis();
  if ((now - s_last_scan) < SCAN_INTERVAL_MS) {
    return;
  }
  s_last_scan = now;
  debounce(sample_raw());
  encoder_poll();
}

uint16_t inputs_key_bitmap(void)      { return (uint16_t)(s_stable & 0xFFFFu); }
int32_t  inputs_encoder_position(void) { return s_enc_position; }
bool     inputs_enc_sw(void)          { return (s_stable >> BTN_ENC_SW) & 1u; }
bool     inputs_prog(void)            { return (s_stable >> BTN_PROG) & 1u; }
