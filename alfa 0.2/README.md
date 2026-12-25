# Grafite OS alfa 0.2

Fondamenta moderne sopra alfa 0.1 (stesso desktop e stesse app):

- Kernel **x86_64 long mode**: avvio 32 bit da GRUB Multiboot, page
  table identity 4 GB, passaggio a 64 bit, GDT/IDT/interrupt a 64 bit, SSE.
- **Avvio UEFI** oltre a GRUB: bootloader in `efi/` (BOOTX64.EFI),
  kernel flat con `make flat` (entry UEFI a offset 0, caricato a 0x100000).
- **Memoria fisica vera** dalla mappa Multiboot/UEFI (bitmap frame),
  paging x86_64 con nuove mappature 4 KB, heap con **free** e coalescenza.
- **Rete Intel e1000**: MAC, anelli RX/TX, DHCP — l'IP vero compare
  nella barra in alto e in Remoto/Connect.
- **Disco AHCI in lettura**: settore 0 letto e verificato in QEMU.

Tutte le funzioni sono elencate nel [README principale](../README.md),
aggiornato a ogni modifica.

## Compilare e provare

```bash
make        # grafite-os.iso (GRUB)
make run    # QEMU x86_64 con e1000 e DHCP
make flat   # build/grafite-flat.bin per UEFI
```
