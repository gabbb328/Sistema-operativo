# Grafite OS — Roadmap

Obiettivo di Gabriele: un sistema operativo da zero, con grafica stile macOS,
capace in futuro di eseguire app **Linux**, **Windows (anche ARM)** e
**macOS (Intel e Apple Silicon)**.

Questo non si ottiene con un trucco: ogni sistema ha formato eseguibile,
librerie e chiamate di sistema diverse. Grafite OS ci arriva a passi,
ognuno verificato in QEMU prima di passare al successivo.
Nessun passo promette "tutte le app": la compatibilità cresce app per app,
come è successo a Wine (Windows) e Darling (macOS).

## Fatto

### alfa 0.0
Kernel x86 32 bit, GRUB Multiboot, GDT/IDT/PIC, tastiera e mouse PS/2,
framebuffer, due finestre incorporate nel kernel, setup e blocco schermo.

### alfa 0.1
- Centro Sicurezza difensivo: firewall, punteggio password, scansione
  file con quarantena degli esempi travestiti, comandi terminale
  `sicurezza`, `scansione`, `firewall on/off`.
- Desktop stile macOS: barra menu con menu Grafite OS, dock con indicatori
  e ingrandimento, icone sul desktop, sfondi a tema.
- Window manager vero: focus, ordine finestre, chiudi/minimizza/massimizza,
  trascinamento, Tab per cambiare finestra, Esc per bloccare.
- App interne: Finder (filesystem in memoria), Terminale con comandi,
  Note, Monitor con dati veri, Impostazioni, Info.
- Timer PIT, log su porta seriale, schermata di panic, framebuffer con
  pitch corretto, tastiera a coda di eventi, Enter nel setup/blocco.

## Prossimi passi

### Emulatore nativo (in alfa 0.1)
- Doppio click in Finder/Download riconosce .ch8, .gb/.gbc, .gba, .nds,
  .3ds/.cia, .nes, .sfc/.smc, .iso/.cue e apre l'app Emulatore.
- Core giocabile: CHIP-8. Core successivi in ordine: Game Boy, NES, GBA,
  Nintendo DS, Nintendo 3DS. Servono filesystem e caricamento ROM vere
  da disco prima di poter giocare file scaricati.

### Server remoto e personalizzazione
- Server automatico all'avvio (impostabile): con il driver di rete l'IP
  comparira' nella barra in alto; collegandosi si vedranno schermo e
  controller stile Steam Deck. Oggi stato e IP segnaposto 0.0.0.0 onesti.
- Barra in alto: server/IP, wifi, batteria/AC, volume, luminosita',
  Centro Controllo con slider e interruttori.
- Dock: widget per ogni app, cartelle Documenti/Download, Cestino,
  magnification opzionale.
- Browser interno grafite://, widget desktop e schermata di blocco,
  blocco con PIN o password (impronta se l'hardware la offre),
  gesti bordi con Shift (luminosita'/volume/scrubber) e F3/cerchio
  per spargere le finestre.

### alfa 0.2 — fondamenta moderne (fatta)
- x86_64 long mode da GRUB e avvio UEFI (bootloader in alfa 0.2/efi/).
- Memoria fisica vera dalla mappa Multiboot/UEFI, paging x86_64,
  heap con free e coalescenza.
- Driver rete e1000 con DHCP (IP vero in barra in alto) e disco
  AHCI in lettura, verificati in QEMU. NVMe e virtio in seguito.

### alfa 0.3 — roadmap 0.3-0.6 compattata (primo strato fatto)
- Setup stile Ubuntu, processi ring-3, syscall, scheduler cooperativo.
- Filesystem FAT su AHCI in lettura/scrittura, ELF nativo/Linux statico.
- Internet HTTP nel Browser (TCP/IP/DNS), PE Windows e Mach-O macOS
  console statici eseguiti davvero, porting ARM64 QEMU virt.
- Resta: GUI esterne, librerie dinamiche, HTTPS, desktop ARM, app
  interne come programmi separati.

### alfa 0.4 — prime app Linux
- Sottoinsieme delle syscall Linux x86_64: programmi ELF statici da terminale
  (hello world, busybox), poi librerie dinamiche e app grafiche semplici.

### alfa 0.5 — prime app Windows
- Caricatore PE/COFF e sottoinsieme Win32 (finestre, file, console):
  prima programmi console, poi GUI semplici. ARM64 tramite emulazione.

### alfa 0.6 — prime app macOS
- Caricatore Mach-O (Intel e Apple Silicon) e sottoinsieme Darwin/AppKit:
  prima strumenti da terminale, poi GUI semplici. Apple Silicon tramite
  emulazione ARM64 (come Reversetta, ma dentro Grafite OS).

### Porting ARM64
- Kernel ARM64 nativo (QEMU virt, poi hardware vero): a quel punto le app
  ARM girano native e quelle x86 in emulazione, e viceversa su Intel.

## Regole del progetto
1. Ogni versione deve compilare e avviarsi in QEMU, con screenshot di prova.
2. Niente finestre segnaposto spacciate per app vere.
3. La grafica resta stile macOS, il nome resta Grafite OS.
