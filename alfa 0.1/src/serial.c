#include "serial.h"
#include "io.h"
#define COM1 0x3F8
void init_serial(void){
    outb(COM1+1,0x00); outb(COM1+3,0x80); outb(COM1+0,0x01); outb(COM1+1,0x00);
    outb(COM1+3,0x03); outb(COM1+2,0xC7); outb(COM1+4,0x0B);
}
void serial_putc(char c){
    int t=100000; while(!(inb(COM1+5)&0x20)&&t--) {}
    outb(COM1,(uint8_t)c);
}
void serial_write(const char*s){ while(*s){ if(*s=='\n') serial_putc('\r'); serial_putc(*s++);} }
void serial_write_dec(uint32_t v){ char b[12]; int i=0; if(!v){serial_putc('0');return;} while(v){b[i++]='0'+v%10;v/=10;} while(i--)serial_putc(b[i]); }
void serial_write_hex(uint32_t v){ const char*h="0123456789ABCDEF"; serial_write("0x"); for(int i=28;i>=0;i-=4)serial_putc(h[(v>>i)&15]); }
