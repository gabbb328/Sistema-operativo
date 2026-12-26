bits 64
section .text
global proc_enter_user
global proc_syscall_entry
global proc_int80_entry
global proc_saved_rsp
global proc_exit_code
extern proc_syscall_handler
extern proc_kernel_stack_top

; proc_enter_user(entry=rdi, stack=rsi) -> ritorna exit code in rax
proc_enter_user:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [rel proc_saved_rsp], rsp
    mov rax, rsi
    push qword 0x1B        ; SS user data
    push rax               ; RSP user
    push qword 0x202       ; RFLAGS IF
    push qword 0x23        ; CS user code
    push rdi               ; RIP
    iretq

global proc_return_kernel
proc_return_kernel:
    mov rsp, [rel proc_saved_rsp]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    mov rax, [rel proc_exit_code]
    ret

; syscall instruction: RCX=ritorno R11=rflags, args RDI RSI RDX R10 R8 R9, num RAX
proc_syscall_entry:
    mov [rel proc_user_rsp], rsp
    mov rsp, [rel proc_kernel_stack_top]
    push rcx
    push r11
    push rdi
    push rsi
    push rdx
    push r10
    push r8
    push r9
    mov rdi, rax
    ; handler(num, a1..a6) gia' in rsi? riordina: handler(rdi=num,rsi=a1,rdx=a2,rcx=a3,r8=a4,r9=a5)
    mov rsi, [rsp+40]
    mov rdx, [rsp+32]
    mov rcx, [rsp+24]
    mov r8, [rsp+16]
    mov r9, [rsp+8]
    call proc_syscall_handler
    add rsp, 48
    pop r11
    pop rcx
    mov rsp, [rel proc_user_rsp]
    db 0x48, 0x0F, 0x07 ; sysretq

; int 0x80: num RAX, args RDI RSI RDX R10 R8 R9
proc_int80_entry:
    cmp rax, 0x1000
    jb .normal
    ; stub Windows: rcx,rdx,r8,r9 -> rdi,rsi,rdx,rcx
    mov rdi, rcx
    mov rsi, rdx
    mov rdx, r8
    mov rcx, r9
    push rcx
    push r11
    push rdi
    push rsi
    push rdx
    push rcx
    push r8
    push r9
    mov rdi, rax
    mov rsi, [rsp+40]
    mov rdx, [rsp+32]
    mov rcx, [rsp+24]
    mov r8, [rsp+16]
    mov r9, [rsp+8]
    call proc_syscall_handler
    add rsp, 48
    pop r11
    pop rcx
    iretq
.normal:
    push rcx
    push r11
    push rdi
    push rsi
    push rdx
    push r10
    push r8
    push r9
    mov rdi, rax
    mov rsi, [rsp+40]
    mov rdx, [rsp+32]
    mov rcx, [rsp+24]
    mov r8, [rsp+16]
    mov r9, [rsp+8]
    call proc_syscall_handler
    add rsp, 48
    pop r11
    pop rcx
    iretq

global task_switch
task_switch:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [rdi], rsp
    mov rsp, rsi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

section .bss
proc_saved_rsp: resq 1
proc_user_rsp: resq 1
proc_exit_code: resq 1
section .note.GNU-stack noalloc noexec nowrite progbits
