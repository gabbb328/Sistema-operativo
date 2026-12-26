#include "proc.h"
#include "serial.h"
#include "idt.h"
#include "timer.h"
/* Processi ring 3, syscall Grafite/Linux/Darwin/Windows-stub, scheduler. */
extern uint8_t tss[];
extern int proc_enter_user(uint64_t entry,uint64_t stack);
extern void proc_syscall_entry(void);
extern void proc_int80_entry(void);
extern void proc_return_kernel(void);
extern uint64_t proc_exit_code;
extern void term_print_user(const char* s,int len);
static uint8_t kernel_stack[65536] __attribute__((aligned(16)));
uint64_t proc_kernel_stack_top=0;
static int current_mode=0;
static int next_pid=2;
void proc_print(const char* s,int len){term_print_user(s,len);}
static void wrmsr(uint32_t msr,uint64_t v){
    asm volatile("wrmsr"::"c"(msr),"a"((uint32_t)v),"d"((uint32_t)(v>>32)));
}
void init_proc(void){
    proc_kernel_stack_top=(uint64_t)(kernel_stack+sizeof(kernel_stack));
    *(uint64_t*)(tss+4)=proc_kernel_stack_top; /* RSP0 */
    idt_set_gate(0x80,(uint64_t)proc_int80_entry,0x08,0xEE);
    wrmsr(0xC0000081,((uint64_t)0x10<<48)|((uint64_t)0x08<<32)); /* STAR */
    wrmsr(0xC0000082,(uint64_t)proc_syscall_entry);              /* LSTAR */
    wrmsr(0xC0000084,0x200);                                     /* SFMASK IF */
    uint32_t lo,hi;asm volatile("rdmsr":"=a"(lo),"=d"(hi):"c"(0xC0000080));
    wrmsr(0xC0000080,((uint64_t)hi<<32|lo)|1);                   /* EFER SCE */
    serial_write("[proc] ring3 + syscall pronti\n");
}
int proc_run_user(uint64_t entry,uint64_t stack_top,int mode){
    current_mode=mode;
    serial_write("[proc] avvio processo ring3 pid=");
    serial_write_dec(next_pid++);serial_write("\n");
    int code=proc_enter_user(entry,stack_top);
    asm volatile("sti");
    serial_write("[proc] processo uscito codice=");serial_write_dec(code);serial_write("\n");
    return code;
}
static int64_t do_write(uint64_t fd,uint64_t buf,uint64_t len){
    if(fd!=1&&fd!=2)return -9;
    if(len>100000)return -22;
    proc_print((const char*)buf,(int)len);
    return (int64_t)len;
}
static void do_exit(uint64_t code){
    proc_exit_code=code;
    proc_return_kernel();
    for(;;)asm volatile("hlt");
}
int64_t proc_syscall_handler(uint64_t num,uint64_t a1,uint64_t a2,uint64_t a3,
                             uint64_t a4,uint64_t a5){
    (void)a4;(void)a5;
    if(current_mode==1){ /* Darwin */
        if(num==0x2000004)return do_write(a1,a2,a3);
        if(num==0x2000001)do_exit(a1);
        return -78;
    }
    if(num>=0x1000){ /* stub Windows */
        if(num==0x1000)return a1==0xFFFFFFF5ULL?1:2; /* GetStdHandle */
        if(num==0x1001||num==0x1003){ /* WriteFile/WriteConsoleA */
            int64_t n=do_write(1,a2,a3);
            if(a4)*(uint32_t*)a4=(uint32_t)n;
            return 1;
        }
        if(num==0x1002)do_exit(a1); /* ExitProcess */
        return 0;
    }
    switch(num){
        case 0: return 0;                       /* read: EOF */
        case 1: return do_write(a1,a2,a3);      /* write */
        case 2: return -2;                      /* open */
        case 3: return 0;                       /* close */
        case 9: return 0x60000000ULL;           /* mmap fisso */
        case 12: return 0x50000000ULL;          /* brk */
        case 21: return 0;                      /* access */
        case 39: return next_pid;               /* getpid */
        case 63: return 0;                      /* uname */
        case 158: return 0;                     /* arch_prctl */
        case 218: return next_pid;              /* set_tid_address */
        case 231: case 60: do_exit(a1); return 0; /* exit */
        default: return -38;
    }
}
/* Scheduler cooperativo kernel: task con stack proprio, yield volontario,
   tick del timer registrato per Monitor. */
#define MAX_TASKS 8
typedef struct { uint64_t rsp; int used; const char* name; } task_t;
static task_t tasks[MAX_TASKS];
static int current_task=0;
static uint8_t task_stacks[MAX_TASKS][16384] __attribute__((aligned(16)));
extern void task_switch(uint64_t* old_rsp,uint64_t new_rsp);
static volatile int demo_counter=0;
int proc_demo_counter(void){return demo_counter;}
static void demo_task(void){
    for(;;){
        demo_counter++;
        task_switch(&tasks[1].rsp,tasks[0].rsp);
    }
}
void proc_start_demo_task(void){
    if(!tasks[1].used){
        tasks[1].used=1;tasks[1].name="contatore";
        uint64_t*sp=(uint64_t*)(task_stacks[1]+sizeof(task_stacks[1]));
        *--sp=(uint64_t)demo_task;
        for(int i=0;i<6;i++)*--sp=0;
        tasks[1].rsp=(uint64_t)sp;
    }
    current_task=1;
    task_switch(&tasks[0].rsp,tasks[1].rsp);
    current_task=0;
}
int proc_tasks_count(void){
    int n=1;for(int i=1;i<MAX_TASKS;i++)if(tasks[i].used)n++;return n;
}
void proc_scheduler_tick(void){(void)timer_ticks();}
