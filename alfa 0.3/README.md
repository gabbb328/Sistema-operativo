# Grafite OS alfa 0.3

Roadmap 0.3-0.6 compattata in un'unica alfa, primo strato reale di ogni
blocco (dettagli e limiti nel [README principale](../README.md)):

- Setup iniziale stile Ubuntu: lingua, tastiera IT/US, utente,
  password, fuso orario, ambienti sviluppatore.
- Processi ring-3, syscall Grafite/Linux/Darwin/Windows-stub,
  scheduler cooperativo.
- Filesystem FAT16/32 su AHCI (lista/leggi/scrivi).
- Internet: ARP/IP/ICMP/DNS/TCP/HTTP, Browser con pagine http vere.
- Programmi console veri da disco: ELF Linux, PE Windows, Mach-O macOS
  (`compat-test/` ha gli hello e lo script per ricostruirli).
- Porting ARM64 in `arm64/` (QEMU virt, EL0 con SVC).

```bash
make        # grafite-os.iso
make run    # QEMU x86_64 con e1000
```
