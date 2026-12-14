#ifndef LOG_H
#define LOG_H

// printf-style logging to the USB CDC serial port (dropped while no terminal is open).
void log_printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
