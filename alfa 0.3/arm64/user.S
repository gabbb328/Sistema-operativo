/* Programma utente EL0 minimo: stampa via SVC e termina via SVC.
   Syscall Grafite ARM64: x8 = numero (1 = scrivi, 2 = esci),
   x0 = puntatore, x1 = lunghezza. */
.section .user,"ax"
.global user_main
user_main:
    adr x0, msg
    mov x1, #(msg_end - msg)
    mov x8, #1
    svc #0
    mov x8, #2
    mov x0, #0
    svc #0
1:  b 1b
msg:
    .ascii "[arm64] ciao da EL0 via SVC\n"
msg_end:
