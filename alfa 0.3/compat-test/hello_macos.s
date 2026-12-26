# Hello Mach-O statico: write(0x2000004), exit(0x2000001) via syscall
    .globl _start
    .text
_start:
    mov $0x2000004, %rax
    mov $1, %rdi
    lea msg(%rip), %rsi
    mov $msg_end-msg, %rdx
    syscall
    mov $0x2000001, %rax
    xor %rdi, %rdi
    syscall
    .section __TEXT,__const
msg: .ascii "Ciao da macOS su Grafite OS!\n"
msg_end:
