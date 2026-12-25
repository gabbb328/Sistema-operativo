#include "gdt.h"
struct gdt_entry_struct { uint16_t limit_low; uint16_t base_low; uint8_t base_middle;
    uint8_t access; uint8_t granularity; uint8_t base_high; } __attribute__((packed));
typedef struct gdt_entry_struct gdt_entry_t;
struct gdt_ptr_struct { uint16_t limit; uint64_t base; } __attribute__((packed));
typedef struct gdt_ptr_struct gdt_ptr_t;
gdt_entry_t gdt_entries[3];
gdt_ptr_t gdt_ptr;
extern void gdt_flush(uint64_t);
void init_gdt(void) {
    gdt_ptr.limit = (sizeof(gdt_entry_t) * 3) - 1;
    gdt_ptr.base = (uint64_t)&gdt_entries;
    gdt_entries[0] = (gdt_entry_t){0,0,0,0,0,0};
    /* codice 64 bit e dati, flat */
    gdt_entries[1] = (gdt_entry_t){0xFFFF,0,0,0x9A,0xAF,0};
    gdt_entries[2] = (gdt_entry_t){0xFFFF,0,0,0x92,0xCF,0};
    gdt_flush((uint64_t)&gdt_ptr);
}
