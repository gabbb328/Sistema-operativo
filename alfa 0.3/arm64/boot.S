.section .text.boot
.global _start
_start:
    /* QEMU virt ci avvia in EL2 (o EL1): scendi a EL1 se serve */
    mrs x0, CurrentEL
    lsr x0, x0, #2
    cmp x0, #2
    b.ne 1f
    mov x0, #(1 << 31)          /* HCR_EL2.RW: EL1 a 64 bit */
    msr hcr_el2, x0
    mov x0, #0x3c5              /* SPSR_EL2: EL1h, interrupt mascherati */
    msr spsr_el2, x0
    adr x0, 1f
    msr elr_el2, x0
    eret
1:
    ldr x0, =__stack_top
    mov sp, x0
    /* azzera BSS */
    ldr x0, =__bss_start
    ldr x1, =__bss_end
2:  cmp x0, x1
    b.ge 3f
    str xzr, [x0], #8
    b 2b
3:
    ldr x0, =vectors
    msr vbar_el1, x0
    isb
    bl kmain
4:  wfi
    b 4b

.section .bss
.align 16
.space 65536
__stack_top:
.space 16384
.global __user_stack_top
__user_stack_top:
