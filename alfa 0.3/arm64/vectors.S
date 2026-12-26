/* Tabella vettori EL1: gestiamo la sync da EL0 (SVC), il resto si ferma. */
.macro VENTRY handler
    .align 7
    b \handler
.endm
.section .text
.align 11
.global vectors
vectors:
    VENTRY hang_handler   /* EL1t sync */
    VENTRY hang_handler   /* EL1t irq */
    VENTRY hang_handler   /* EL1t fiq */
    VENTRY hang_handler   /* EL1t serror */
    VENTRY hang_handler   /* EL1h sync */
    VENTRY hang_handler   /* EL1h irq */
    VENTRY hang_handler   /* EL1h fiq */
    VENTRY hang_handler   /* EL1h serror */
    VENTRY svc_entry      /* EL0 sync: SVC */
    VENTRY hang_handler   /* EL0 irq */
    VENTRY hang_handler   /* EL0 fiq */
    VENTRY hang_handler   /* EL0 serror */
    VENTRY hang_handler
    VENTRY hang_handler
    VENTRY hang_handler
    VENTRY hang_handler

svc_entry:
    sub sp, sp, #256
    stp x0, x1, [sp, #0]
    stp x2, x3, [sp, #16]
    stp x4, x5, [sp, #32]
    stp x6, x7, [sp, #48]
    stp x8, x9, [sp, #64]
    stp x10, x11, [sp, #80]
    stp x12, x13, [sp, #96]
    stp x14, x15, [sp, #112]
    stp x16, x17, [sp, #128]
    stp x18, x19, [sp, #144]
    stp x20, x21, [sp, #160]
    stp x22, x23, [sp, #176]
    stp x24, x25, [sp, #192]
    stp x26, x27, [sp, #208]
    stp x28, x29, [sp, #224]
    str x30, [sp, #240]
    mov x0, sp
    bl svc_handler
    ldp x0, x1, [sp, #0]
    ldp x2, x3, [sp, #16]
    ldp x4, x5, [sp, #32]
    ldp x6, x7, [sp, #48]
    ldp x8, x9, [sp, #64]
    ldp x10, x11, [sp, #80]
    ldp x12, x13, [sp, #96]
    ldp x14, x15, [sp, #112]
    ldp x16, x17, [sp, #128]
    ldp x18, x19, [sp, #144]
    ldp x20, x21, [sp, #160]
    ldp x22, x23, [sp, #176]
    ldp x24, x25, [sp, #192]
    ldp x26, x27, [sp, #208]
    ldp x28, x29, [sp, #224]
    ldr x30, [sp, #240]
    add sp, sp, #256
    eret

hang_handler:
    bl unexpected_exception
1:  wfi
    b 1b

/* Salta al programma utente in EL0: x0 = entry, x1 = stack EL0 */
.global enter_el0
enter_el0:
    msr sp_el0, x1
    msr elr_el1, x0
    mov x0, #0                  /* SPSR: EL0t, interrupt abilitati */
    msr spsr_el1, x0
    eret
