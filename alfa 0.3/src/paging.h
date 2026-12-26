#ifndef PAGING_H
#define PAGING_H
#include <stdint.h>
#include "multiboot.h"
void init_pmm(multiboot_info_t* mb);
uint64_t pmm_total_bytes(void);
uint64_t pmm_free_bytes(void);
uint64_t pmm_alloc_frame(void);
void pmm_free_frame(uint64_t addr);
void init_paging(void);
int paging_map(uint64_t virt,uint64_t phys,int writable);
int paging_map_user(uint64_t virt,uint64_t phys);
uint64_t paging_cr3(void);
#endif
