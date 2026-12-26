#ifndef PROC_H
#define PROC_H
#include <stdint.h>
/* Processi ring 3 + syscall. mode: 0=Grafite/Linux int0x80+syscall,
   1=Darwin syscall, 2=Windows (entry con stack, ritorna con ret) */
void init_proc(void);
int proc_run_user(uint64_t entry,uint64_t stack_top,int mode);
void proc_print(const char* s,int len);
int proc_tasks_count(void);
void proc_scheduler_tick(void);
void proc_start_demo_task(void);
int proc_demo_counter(void);
#endif
