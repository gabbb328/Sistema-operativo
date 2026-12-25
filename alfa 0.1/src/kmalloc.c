#include "kmalloc.h"
/* Allocatore bump: semplice e prevedibile per questa fase.
   kfree() e' ancora un no-op: vero heap quando ci saranno processi (ROADMAP.md). */
#define HEAP_SIZE (16*1024*1024)
static uint8_t heap_memory[HEAP_SIZE] __attribute__((aligned(16)));
static uint32_t heap_current=0;
void init_kmalloc(void){heap_current=0;}
void* kmalloc(size_t size){size=(size+15)&~(size_t)15; if(heap_current+size>HEAP_SIZE)return 0; void*p=&heap_memory[heap_current]; heap_current+=size; return p;}
void kfree(void*ptr){(void)ptr;}
uint32_t kmalloc_used(void){return heap_current;}
uint32_t kmalloc_total(void){return HEAP_SIZE;}
