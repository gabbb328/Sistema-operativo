#ifndef TIMER_H
#define TIMER_H
#include <stdint.h>
void init_timer(uint32_t hz);
uint32_t timer_ticks(void);
uint32_t timer_seconds(void);
void timer_sleep_ticks(uint32_t ticks);
#endif
