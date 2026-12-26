# Hello Linux/Grafite statico: write(1,msg,len), exit(0) via syscall
    .globl _start
    .text
_start:
    mov $1, %rax          # write
    mov $1, %rdi
    lea msg(%rip), %rsi
    mov $msg_end-msg, %rdx
    syscall
    mov $60, %rax         # exit
    xor %rdi, %rdi
    syscall
    .section .rodata
msg: .ascii "Ciao da Linux su Grafite OS!\n"
msg_end:
