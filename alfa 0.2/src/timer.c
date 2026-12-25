#include "timer.h"
#include "irq.h"
#include "io.h"
static volatile uint32_t ticks=0;
static uint32_t freq=100;
static void timer_cb(registers_t r){(void)r;ticks++;}
void init_timer(uint32_t hz){
    freq=hz; register_interrupt_handler(32,timer_cb);
    uint32_t div=1193182/hz; if(div>65535)div=65535;
    outb(0x43,0x36); outb(0x40,div&0xFF); outb(0x40,(div>>8)&0xFF);
}
uint32_t timer_ticks(void){return ticks;}
uint32_t timer_seconds(void){return freq?ticks/freq:0;}
void timer_sleep_ticks(uint32_t n){uint32_t end=ticks+n; while((int32_t)(ticks-end)<0) asm volatile("hlt");}
