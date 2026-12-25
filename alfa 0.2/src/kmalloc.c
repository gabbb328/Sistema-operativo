#include "kmalloc.h"
/* Heap del kernel con free vero: lista libera con coalescenza (alfa 0.2). */
#define HEAP_SIZE (32*1024*1024)
static uint8_t heap_memory[HEAP_SIZE] __attribute__((aligned(16)));
typedef struct block { size_t size; struct block* next; int free; } block_t;
static block_t* heap_head=0;
static size_t heap_used_bytes=0;
void init_kmalloc(void){
    heap_head=(block_t*)heap_memory;
    heap_head->size=HEAP_SIZE-sizeof(block_t);
    heap_head->next=0; heap_head->free=1; heap_used_bytes=0;
}
void* kmalloc(size_t size){
    if(!heap_head)init_kmalloc();
    size=(size+15)&~(size_t)15;
    for(block_t*b=heap_head;b;b=b->next){
        if(b->free&&b->size>=size){
            if(b->size>=size+sizeof(block_t)+16){
                block_t*nb=(block_t*)((uint8_t*)b+sizeof(block_t)+size);
                nb->size=b->size-size-sizeof(block_t);
                nb->next=b->next; nb->free=1;
                b->next=nb; b->size=size;
            }
            b->free=0; heap_used_bytes+=b->size;
            return (uint8_t*)b+sizeof(block_t);
        }
    }
    return 0;
}
void kfree(void*ptr){
    if(!ptr)return;
    block_t*b=(block_t*)((uint8_t*)ptr-sizeof(block_t));
    if(b->free)return;
    b->free=1; heap_used_bytes-=b->size;
    for(block_t*c=heap_head;c&&c->next;){
        if(c->free&&c->next->free){
            c->size+=sizeof(block_t)+c->next->size;
            c->next=c->next->next;
        }else c=c->next;
    }
}
uint32_t kmalloc_used(void){return (uint32_t)heap_used_bytes;}
uint32_t kmalloc_total(void){return HEAP_SIZE;}
