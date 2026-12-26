# Grafite OS alfa 0.3 — porting ARM64

Kernel ARM64 minimo ma vero per QEMU `virt` (Cortex-A72). Non è il
desktop x86_64: è la base nativa ARM su cui crescerà.

## Cosa è reale

- Boot assembly: discesa EL2 → EL1, stack, azzeramento BSS, vettori EL1.
- UART PL011 (`0x09000000`) con log `[arm64] Grafite OS alfa 0.3`.
- Timer generico ARM (`cntfrq_el0`/`cntpct_el0`) con delay in ms.
- Framebuffer **ramfb** 1024×768 via fw_cfg (config DMA scritta e
  riletta per verifica): sfondo e card di setup disegnati dal kernel.
- Setup testuale via UART: prompt nome utente con eco dell'input.
- Programma utente **EL0** vero (`user.S`): stampa con syscall SVC
  (x8=1 scrivi) e termina con SVC (x8=2 esci), gestite dal vettore
  sync EL0 in EL1.

## Compilare e provare

Servono `gcc-aarch64-linux-gnu` e `qemu-system-arm`:

```bash
make
make run
```

`make run` esegue:
`qemu-system-aarch64 -machine virt -cpu cortex-a72 -m 512M -kernel grafite-arm64.elf -serial stdio -display none -device ramfb`

Scrivi il nome utente e premi Invio: il programma EL0 stampa
`[arm64] ciao da EL0 via SVC` e termina.

## Limiti onesti

- Niente desktop completo ARM, niente MMU/paging, niente processi
  multipli o scheduler: un solo programma EL0 incorporato.
- Niente app x86: su ARM gireranno native le app ARM; quelle x86
  richiederanno emulazione, come da roadmap.
- Provato solo in QEMU virt, non su hardware ARM vero.
- Lo screendump headless di QEMU mostra una console fittizia
  640×480: la config ramfb è verificata rileggendola da fw_cfg,
  ma la prova visiva del framebuffer resta da fare con display vero.
