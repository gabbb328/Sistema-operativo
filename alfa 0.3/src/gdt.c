#include "gdt.h"
struct gdt_entry_struct { uint16_t limit_low; uint16_t base_low; uint8_t base_middle;
    uint8_t access; uint8_t granularity; uint8_t base_high; } __attribute__((packed));
typedef struct gdt_entry_struct gdt_entry_t;
struct gdt_ptr_struct { uint16_t limit; uint64_t base; } __attribute__((packed));
typedef struct gdt_ptr_struct gdt_ptr_t;
gdt_entry_t gdt_entries[7];
uint8_t tss[104] __attribute__((aligned(16)));
gdt_ptr_t gdt_ptr;
extern void gdt_flush(uint64_t);
void init_gdt(void) {
    gdt_ptr.limit = (sizeof(gdt_entry_t) * 7) - 1;
    gdt_ptr.base = (uint64_t)&gdt_entries;
    gdt_entries[0] = (gdt_entry_t){0,0,0,0,0,0};
    /* codice 64 bit e dati, flat */
    gdt_entries[1] = (gdt_entry_t){0xFFFF,0,0,0x9A,0xAF,0};
    gdt_entries[2] = (gdt_entry_t){0xFFFF,0,0,0x92,0xCF,0};
    gdt_entries[3] = (gdt_entry_t){0xFFFF,0,0,0xF2,0xCF,0}; /* dati user */
    gdt_entries[4] = (gdt_entry_t){0xFFFF,0,0,0xFA,0xAF,0}; /* codice user 64 */
    for(int i=0;i<104;i++)tss[i]=0;
    uint64_t tb=(uint64_t)tss;
    gdt_entries[5] = (gdt_entry_t){103,(uint16_t)tb,(uint8_t)(tb>>16),0x89,0,(uint8_t)(tb>>24)};
    gdt_entries[6] = (gdt_entry_t){(uint16_t)(tb>>32),(uint16_t)(tb>>48),0,0,0,0};
    gdt_flush((uint64_t)&gdt_ptr);
    asm volatile("ltr %%ax"::"a"((uint16_t)0x28));
}
