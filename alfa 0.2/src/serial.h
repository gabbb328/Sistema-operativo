#ifndef SERIAL_H
#define SERIAL_H
#include <stdint.h>
void init_serial(void);
void serial_putc(char c);
void serial_write(const char *s);
void serial_write_dec(uint32_t v);
void serial_write_hex(uint32_t v);
#endif
