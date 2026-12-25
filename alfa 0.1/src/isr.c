#include "isr.h"
#include "serial.h"
extern void kernel_panic(uint32_t int_no,uint32_t err,uint32_t eip);
void isr_handler(registers_t regs){
    serial_write("[PANIC] eccezione "); serial_write_dec(regs.int_no);
    serial_write(" err="); serial_write_hex(regs.err_code);
    serial_write(" eip="); serial_write_hex(regs.eip); serial_write("\n");
    kernel_panic(regs.int_no,regs.err_code,regs.eip);
    for(;;) asm volatile("cli; hlt");
}
