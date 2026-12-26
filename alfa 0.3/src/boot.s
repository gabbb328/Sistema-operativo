; Grafite OS alfa 0.2 - avvio 32 bit (GRUB Multiboot) -> long mode x86_64
MBALIGN  equ 1 << 0
MEMINFO  equ 1 << 1
VIDINFO  equ 1 << 2
FLAGS    equ MBALIGN | MEMINFO | VIDINFO
MAGIC    equ 0x1BADB002
CHECKSUM equ -(MAGIC + FLAGS)

section .multiboot
align 4
    dd MAGIC
    dd FLAGS
    dd CHECKSUM
    dd 0, 0, 0, 0, 0
    dd 0
    dd 1024
    dd 768
    dd 32

section .bss
align 4096
pml4:       resb 4096
pdpt:       resb 4096
pd:         resb 4096 * 4
align 16
stack_bottom: resb 65536
stack_top:

section .rodata
align 8
gdt64:
    dq 0
    dq 0x00AF9A000000FFFF   ; codice 64 bit
    dq 0x00CF92000000FFFF   ; dati
gdt64_ptr:
    dw 23
    dd gdt64

section .text
bits 32
global _start:function (_start.end - _start)
_start:
    mov esp, stack_top
    mov edi, eax            ; magic
    mov esi, ebx            ; multiboot info
    ; identity map primi 4 GB con pagine da 2 MB
    mov eax, pdpt
    or eax, 0x03
    mov [pml4], eax
    mov ecx, 0
.pdpt_loop:
    mov eax, pd
    mov edx, ecx
    shl edx, 12
    add eax, edx
    or eax, 0x03
    mov [pdpt + ecx*8], eax
    inc ecx
    cmp ecx, 4
    jne .pdpt_loop
    mov ecx, 0
.pd_loop:
    mov eax, ecx
    shl eax, 21
    or eax, 0x83            ; present + writable + huge page
    mov [pd + ecx*8], eax
    inc ecx
    cmp ecx, 2048
    jne .pd_loop
    mov eax, pml4
    mov cr3, eax
    mov eax, cr4
    or eax, 1 << 5          ; PAE
    mov cr4, eax
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8          ; LME
    wrmsr
    mov eax, cr0
    or eax, 1 << 31         ; paging -> long mode
    mov cr0, eax
    lgdt [gdt64_ptr]
    jmp 0x08:long_mode
.end:

bits 64
long_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov rsp, stack_top
    and rsp, -16
    ; abilita SSE (il C compilato puo' usarla)
    mov rax, cr0
    and rax, ~(1 << 2)
    or rax, 1 << 1
    mov cr0, rax
    mov rax, cr4
    or rax, (1 << 9) | (1 << 10)
    mov cr4, rax
    extern kernel_main
    call kernel_main
    cli
.hang:
    hlt
    jmp .hang

; Entry per UEFI: gia' in long mode, RDI=magic RSI=multiboot info,
; identity mapping e stack forniti dal bootloader EFI.
section .text.uefi
global _start_uefi
_start_uefi:
    and rsp, -16
    ; azzera BSS (il binario flat non la contiene)
    extern _bss_start
    extern _kernel_end
    lea rdi, [rel _bss_start]
    lea rcx, [rel _kernel_end]
    sub rcx, rdi
    xor eax, eax
    rep stosb
    ; ripristina magic/info passati in RDI/RSI dal bootloader:
    ; RDI e' stato usato sopra, quindi il bootloader li passa anche
    ; in R12/R13 (vedi efi/README) e qui li recuperiamo.
    mov rdi, r12
    mov rsi, r13
    extern kernel_main
    call kernel_main
    cli
.hang2:
    hlt
    jmp .hang2

section .note.GNU-stack noalloc noexec nowrite progbits
