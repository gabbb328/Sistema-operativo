; Kernel di PROVA minimo per il bootloader UEFI di Grafite OS alfa 0.2.
; NON e' il kernel vero: verifica solo il contratto di avvio.
; Entry 64-bit a offset 0, caricato a 0x100000.
; RDI/R12 = 0x2BADB002, RSI/R13 = multiboot_info.
; Scrive "UEFI OK" su seriale 0x3F8, disegna un rettangolo verde
; nel framebuffer GOP, poi si ferma.
bits 64
org 0x100000

start:
    ; verifica magic in R12
    cmp r12d, 0x2BADB002
    jne .fail
    ; seriale: init minimo COM1
    mov dx, 0x3F9
    xor al, al
    out dx, al          ; interrupt off
    mov dx, 0x3FB
    mov al, 0x80
    out dx, al          ; DLAB
    mov dx, 0x3F8
    mov al, 0x01
    out dx, al          ; divisore 1 (115200)
    mov dx, 0x3F9
    xor al, al
    out dx, al
    mov dx, 0x3FB
    mov al, 0x03
    out dx, al          ; 8N1
    ; stampa messaggio
    lea rsi, [rel msg]
.print:
    lodsb
    test al, al
    jz .draw
    mov bl, al
.wait:
    mov dx, 0x3FD
    in al, dx
    test al, 0x20
    jz .wait
    mov dx, 0x3F8
    mov al, bl
    out dx, al
    jmp .print
.draw:
    ; framebuffer da multiboot_info in R13:
    ; addr u64 @88, pitch u32 @96, width @100, height @104
    mov rax, [r13 + 88]
    test rax, rax
    jz .hang
    mov ecx, [r13 + 96]     ; pitch
    ; rettangolo verde 200x120 a (60,60)
    mov r8d, 60             ; y
.row:
    mov r9, rax
    mov eax, r8d
    imul eax, ecx
    add r9, rax
    lea r9, [r9 + 60*4]
    mov r10d, 200
.col:
    mov dword [r9], 0x0034C759
    add r9, 4
    dec r10d
    jnz .col
    mov rax, [r13 + 88]
    inc r8d
    cmp r8d, 180
    jl .row
    jmp .hang
.fail:
    ; magic sbagliato: scrivi "FAIL" su seriale grezza
    mov dx, 0x3F8
    mov al, 'F'
    out dx, al
.hang:
    cli
    hlt
    jmp .hang

msg: db "UEFI OK", 10, 0
