#include "isr.h"
#include "serial.h"
extern void kernel_panic(uint32_t int_no,uint32_t err,uint32_t eip);
void isr_handler(registers_t* regs){
    serial_write("[PANIC] eccezione "); serial_write_dec((uint32_t)regs->int_no);
    serial_write(" err="); serial_write_hex((uint32_t)regs->err_code);
    serial_write(" rip="); serial_write_hex((uint32_t)regs->rip); serial_write("\n");
    kernel_panic((uint32_t)regs->int_no,(uint32_t)regs->err_code,(uint32_t)regs->rip);
    for(;;) asm volatile("cli; hlt");
}
