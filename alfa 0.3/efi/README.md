# Bootloader UEFI — Grafite OS alfa 0.2

Applicazione UEFI x86_64 freestanding (`main.c`, header EFI definiti a
mano, nessuna dipendenza da gnu-efi) che avvia il kernel alfa 0.2.

## Cosa fa

1. Trova il Graphics Output Protocol e imposta 1024×768 se disponibile
   (altrimenti tiene la modalità corrente).
2. Apre il file system del volume di boot e carica `\grafite.bin`
   (binario flat, entry a offset 0) a `0x100000` con `AllocatePages`.
3. Costruisce una struct `multiboot_info` compatibile: framebuffer GOP
   (addr u64 a offset 88, pitch 96, width 100, height 104, bpp 108) e
   memory map UEFI convertita in voci mmap Multiboot (type 1 = usabile,
   incluse le regioni Boot Services/Loader liberate all'uscita;
   Runtime Services marcate riservate).
4. `ExitBootServices` con retry sulla memory map.
5. Identity mapping dei primi 4GB con pagine da 2MB, stack nuovo da
   128KB, salto al kernel con:
   - `RDI` = `R12` = `0x2BADB002`
   - `RSI` = `R13` = puntatore a `multiboot_info`

## Compilare

Servono `clang` + `ld.lld` (in alternativa mingw-w64 con gli stessi
flag PE/COFF: `-Wl,--subsystem,10 -e efi_main`):

```bash
make            # BOOTX64.EFI
```

## Provare in QEMU/OVMF

```bash
make esp.img    # ESP FAT con BOOTX64.EFI + kernel di prova
make run-test   # QEMU + OVMF, seriale su stdio
```

Il kernel di prova in `test/` **non è il kernel vero**: verifica il
contratto di avvio scrivendo `UEFI OK` su seriale e disegnando un
rettangolo verde nel framebuffer.

Con il kernel vero (`make flat` in `alfa 0.2/`):

```bash
make esp-real.img   # ESP con build/grafite-flat.bin come \grafite.bin
```

## Esito prove (25 dicembre 2026, QEMU q35 + OVMF, 256MB)

- Kernel di prova: seriale `Grafite OS alfa 0.2 - bootloader UEFI`,
  `Kernel caricato a 0x100000`, `UEFI OK`; screenshot 1024×768 con
  rettangolo verde (`test/uefi-test.png`).
- Kernel vero `grafite-flat.bin`: seriale
  `[boot] Grafite OS alfa 0.2`, framebuffer 1024×768 pitch 4096,
  `[boot] desktop pronto, setup iniziale`; screenshot con schermata
  setup Grafite (`test/uefi-real.png`).

## Limiti onesti

- Provato solo in QEMU/OVMF, non su hardware vero né Secure Boot
  (BOOTX64.EFI non è firmato).
- Carica solo `\grafite.bin` dalla ESP del volume di boot; niente
  menu, niente altri file system, niente initrd.
- Identity mapping solo primi 4GB; framebuffer e strutture sono
  allocati sotto i 4GB, il kernel deve restare in quell'intervallo
  finché non imposta le sue page table.
- I binari (`BOOTX64.EFI`, immagini ESP) non vanno committati:
  si rigenerano con `make`.
