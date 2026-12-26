#include "paging.h"
#include "serial.h"
/* Memoria fisica vera dalla mappa Multiboot/UEFI + paging x86_64.
   L'avvio ha gia' identity-map dei primi 4 GB (pagine 2 MB);
   qui gestiamo frame fisici e nuove mappature 4 KB sopra 4 GB. */
#define MAX_FRAMES (8*1024*1024) /* fino a 32 GB */
static uint8_t frame_bitmap[MAX_FRAMES/8];
static uint64_t total_bytes=0, free_frames=0, max_addr=0;
static void set_frame(uint64_t a){frame_bitmap[a/4096/8]|=1<<((a/4096)%8);}
static void clear_frame(uint64_t a){frame_bitmap[a/4096/8]&=~(1<<((a/4096)%8));}
static int test_frame(uint64_t a){return frame_bitmap[a/4096/8]>>((a/4096)%8)&1;}
typedef struct { uint32_t size; uint64_t addr; uint64_t len; uint32_t type; } __attribute__((packed)) mmap_entry_t;
extern uint8_t _kernel_end;
void init_pmm(multiboot_info_t* mb){
    for(int i=0;i<MAX_FRAMES/8;i++)frame_bitmap[i]=0xFF;
    total_bytes=0; free_frames=0; max_addr=0;
    if(mb&&(mb->flags&(1<<6))&&mb->mmap_addr){
        uint8_t*p=(uint8_t*)(uint64_t)mb->mmap_addr;
        uint8_t*end=p+mb->mmap_length;
        while(p<end){
            mmap_entry_t*e=(mmap_entry_t*)p;
            if(e->type==1){
                total_bytes+=e->len;
                uint64_t a=(e->addr+4095)&~4095ULL;
                uint64_t z=(e->addr+e->len)&~4095ULL;
                for(;a<z;a+=4096){
                    if(a/4096<MAX_FRAMES){clear_frame(a);free_frames++;}
                    if(a>max_addr)max_addr=a;
                }
            }
            p+=e->size+4;
        }
    }
    /* riserva primo MB e kernel */
    uint64_t kend=(uint64_t)&_kernel_end;
    for(uint64_t a=0;a<kend+0x100000;a+=4096)
        if(!test_frame(a)){set_frame(a);if(free_frames)free_frames--;}
    serial_write("[pmm] RAM usabile MB=");serial_write_dec((uint32_t)(total_bytes/1048576));
    serial_write(" libera MB=");serial_write_dec((uint32_t)(free_frames*4096/1048576));
    serial_write("\n");
}
uint64_t pmm_total_bytes(void){return total_bytes;}
uint64_t pmm_free_bytes(void){return free_frames*4096;}
uint64_t pmm_alloc_frame(void){
    for(uint64_t i=0;i<MAX_FRAMES;i++){
        uint64_t a=i*4096;
        if(!test_frame(a)){set_frame(a);free_frames--;return a;}
    }
    return 0;
}
void pmm_free_frame(uint64_t addr){
    if(addr&&test_frame(addr)){clear_frame(addr);free_frames++;}
}
uint64_t paging_cr3(void){uint64_t v;asm volatile("mov %%cr3,%0":"=r"(v));return v;}
void init_paging(void){
    serial_write("[paging] long mode, identity 4GB, cr3=");
    serial_write_hex((uint32_t)paging_cr3());serial_write("\n");
}
static uint64_t* table_entry(uint64_t* table,int idx,int create){
    if(!(table[idx]&1)){
        if(!create)return 0;
        uint64_t f=pmm_alloc_frame();if(!f)return 0;
        uint64_t*nt=(uint64_t*)f;
        for(int i=0;i<512;i++)nt[i]=0;
        table[idx]=f|3;
    }
    if(table[idx]&(1ULL<<7)){
        /* suddividi pagina grande 2MB in tabella 4KB identity */
        uint64_t base=table[idx]&~0x1FFFFFULL;
        uint64_t f=pmm_alloc_frame();if(!f)return 0;
        uint64_t*nt=(uint64_t*)f;
        for(int i=0;i<512;i++)nt[i]=(base+i*4096)|3;
        table[idx]=f|7; /* present+rw+user: il controllo vero e' nella PT */
        return nt;
    }
    return (uint64_t*)(table[idx]&~0xFFFULL);
}
int paging_map(uint64_t virt,uint64_t phys,int writable){
    uint64_t*pml4=(uint64_t*)paging_cr3();
    uint64_t*pdpt=table_entry(pml4,(virt>>39)&511,1);if(!pdpt)return 0;
    uint64_t*pd=table_entry(pdpt,(virt>>30)&511,1);if(!pd)return 0;
    uint64_t*pt=table_entry(pd,(virt>>21)&511,1);if(!pt)return 0;
    pt[(virt>>12)&511]=(phys&~0xFFFULL)|1|(writable?2:0);
    asm volatile("invlpg (%0)"::"r"(virt):"memory");
    return 1;
}

int paging_map_user(uint64_t virt,uint64_t phys){
    uint64_t*pml4=(uint64_t*)paging_cr3();
    uint64_t*pdpt=table_entry(pml4,(virt>>39)&511,1);if(!pdpt)return 0;
    pml4[(virt>>39)&511]|=4;
    uint64_t*pd=table_entry(pdpt,(virt>>30)&511,1);if(!pd)return 0;
    pdpt[(virt>>30)&511]|=4;
    uint64_t*pt=table_entry(pd,(virt>>21)&511,1);if(!pt)return 0;
    pd[(virt>>21)&511]|=4;
    pt[(virt>>12)&511]=(phys&~0xFFFULL)|7;
    asm volatile("invlpg (%0)"::"r"(virt):"memory");
    return 1;
}
