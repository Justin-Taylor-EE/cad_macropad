#include "log.h"
#include "tusb.h"
#include <stdarg.h>
#include <stdio.h>

void log_printf(const char* fmt, ...) {
  if (!tud_cdc_connected()) {
    return;
  }
  char buf[192];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    return;
  }
  if (n >= (int) sizeof(buf)) {
    n = sizeof(buf) - 1;
  }
  // Drops what does not fit in the TX FIFO rather than blocking the main loop.
  tud_cdc_write(buf, (uint32_t) n);
  tud_cdc_write_flush();
}
