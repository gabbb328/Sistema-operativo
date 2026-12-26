# Grafite OS

Sistema operativo da zero di Gabriele, con grafica stile macOS.
Obiettivo a lungo termine: eseguire app Linux, Windows (anche ARM) e
macOS (Intel e Apple Silicon), un passo alla volta — vedi [ROADMAP.md](ROADMAP.md).

> **Regola del progetto:** a ogni modifica, tutte le funzioni aggiunte
> nel sistema operativo vanno scritte anche in questo README.

## Versioni

- **`alfa 0.3/`** — versione attuale: setup stile Ubuntu, processi
  ring-3 con syscall, filesystem FAT su disco, internet HTTP nel
  Browser, programmi console Linux/Windows/macOS eseguiti davvero,
  porting ARM64 in `alfa 0.3/arm64/`.
- **`alfa 0.2/`** — fondamenta: kernel x86_64 (long mode) con
  avvio GRUB e UEFI, memoria fisica vera, paging, heap con free,
  rete e1000 con DHCP e disco AHCI in lettura. Stesse app e desktop
  di alfa 0.1. Compila con `make`, si prova con `make run` (QEMU).
- **`alfa 0.1/`** — desktop completo a 32 bit.
- **`alfa 0.0/`** — prima versione: kernel x86 32 bit con due finestre
  incorporate, setup e blocco schermo.

## Funzioni (alfa 0.3, ereditate da alfa 0.1/0.2)

### Desktop stile macOS
- Barra menu con logo, app attiva, menu File/Modifica/Vista/Aiuto,
  server/IP, wifi, batteria/AC, volume, luminosità, data e ora
- Centro Controllo: slider luminosità (scurisce davvero lo schermo) e
  volume, interruttori server remoto, magnification dock, widget desktop
- Dock con magnification opzionale, indicatori app aperte, cartelle
  Documenti/Download e Cestino
- Widget nel dock per ogni app (passa il mouse sull'icona): dati veri e
  azioni rapide; Calcolatrice nel dock con decimali e copia del risultato
- Icone disegnate per ogni app; le app/giochi esterni scaricati ricevono
  un'icona trasformata nello stile Grafite in base al tipo
  (.app/.dmg, .exe/.msi, .elf/.AppImage, giochi console, documenti)
- Window manager vero: focus, z-order, minimizza, massimizza, trascina,
  semafori rosso/giallo/verde, Tab per cambiare app
- Finestre sparse (Exposé) con F3, comando `finestre` o cerchio col mouse
- Gesti bordi con Shift tenuto: sinistra luminosità, destra volume,
  sopra scrubber multimediale
- Widget sul desktop: orologio/data/server e dado cliccabile
- 4 sfondi (Grafite, Oceano, Tramonto, Foresta) e colore accento a scelta
- Personalizzazione in Impostazioni: magnification, widget desktop e
  schermata di blocco, server automatico, blocco con PIN, stile testo

### Setup, blocco e sicurezza
- Setup iniziale: nome utente e password
- **Scelta ambienti sviluppatore allo startup**: Web, Python, Java,
  C/C++, Rust, Go, Mobile, Giochi — selezioni con click o tasti 1-8,
  Grafite li installa con barra di avanzamento
- Blocco schermo con password o PIN (tastierino numerico), widget su
  schermata di blocco (orologio, Sicurezza, dado); impronta digitale
  quando l'hardware la offre
- Centro Sicurezza difensivo: firewall attivabile, punteggio password,
  stato rete/porte, scansione didattica con quarantena degli esempi
  sospetti (Server.exe con icona JPG, svchost.exe)

### App
- **Finder** — Recenti, Applicazioni, Documenti, Download, Sistema,
  Cestino; doppio click sui giochi apre l'Emulatore
- **Terminale** — comandi: `aiuto`, `info`, `app`, `apri <app>`, `data`,
  `echo`, `compat`, `dado`, `download`, `applicazioni`, `sicurezza`,
  `scansione`, `firewall on/off`, `widget <app>`, `incolla`, `controllo`,
  `finestre`, `server`, `luminosita <n>`, `volume <n>`, `ai`,
  `token <1-4> <n>`, `pulisci`, `blocca`, `riavvia`
- **Note** — editor di testo con cursore lampeggiante
- **Calcolatrice** — tastierino e tastiera, più widget nel dock
- **Monitor** — versione, risoluzione, RAM, heap del kernel, uptime
- **Sicurezza** — Centro Sicurezza difensivo (vedi sopra)
- **Emulatore** — doppio click in Download su .ch8, .gb/.gbc, .gba,
  .nds, .3ds/.cia, .nes, .sfc/.smc, .iso/.cue; core CHIP-8 giocabile,
  altri core in ordine Game Boy → NES → GBA → Nintendo DS → 3DS;
  controller stile Steam Deck nella finestra
- **Browser** — pagine interne `grafite://home`, `grafite://download`,
  `grafite://sicurezza`, `grafite://info`, `grafite://server`;
  internet vero con il driver di rete
- **Remoto** — server automatico all'avvio: dal telefono (link con IP
  nella barra in alto) launcher app, dock nascosta, widget
  timer/musica/agente, manopole, slider ai bordi, controller
- **Connect** — collegamento tipo iPhone–Mac per tutti i dispositivi:
  pairing con QR/codice, copia e incolla universale, condivisione
  schermo, file/foto, notifiche e Handoff; companion installabile
  (PWA) in `alfa 0.1/remote/`, sorgenti Android (APK) e iOS (IPA)
  in `alfa 0.1/companion/`
- **Sviluppo** — ambienti sviluppatore installati e loro stato,
  "Installa tutto" e ritorno alla scelta allo startup
- **Impostazioni** — sfondo, accento, utente, personalizzazione
- **Info** — versione e privacy: niente pubblicità, account o tracciamento

### Widget AI nativo
Puntino bianco sul bordo destro: si espande con animazione e mostra
anelli percentuali, token usati, spesa stimata e budget per Muse,
ChatGPT, Gemini e Copilot. Contatori locali per ora
(`token 1 42000` nel Terminale), collegamento agli account AI con la rete.

### Alfa 0.3 (roadmap 0.3-0.6 compattata, primo strato reale)
- Setup iniziale stile Ubuntu: lingua, layout tastiera (IT/US vero),
  nome utente, password, fuso orario, ambienti sviluppatore
- Processi ring-3 veri con TSS, syscall Grafite/Linux (int 0x80 e
  istruzione syscall), scheduler cooperativo con task contatore
- Filesystem FAT16/32 su disco AHCI: lista, lettura e scrittura file
  (comandi Terminale `disco`, `cat`, `scrivi`)
- Internet: stack ARP/IP/ICMP/UDP-DNS/TCP/HTTP sopra e1000; Browser
  scarica pagine http vere (niente HTTPS ancora, Chrome vero no:
  browser Grafite preinstallato)
- Compatibilita' console: ELF64 statico Linux/Grafite, PE32+ Windows
  con import kernel32 (GetStdHandle/WriteFile/ExitProcess/
  WriteConsoleA), Mach-O 64 statico macOS — hello veri eseguiti in
  ring 3 da disco FAT (comando `esegui <file>`); niente GUI ne'
  librerie dinamiche ancora
- Porting ARM64 (QEMU virt): boot EL1, UART, timer, ramfb, setup
  testuale, programma EL0 con SVC; niente desktop ARM completo

### Kernel alfa 0.2
- x86_64 long mode freestanding (C + NASM), avvio GRUB Multiboot e
  UEFI (bootloader in `alfa 0.2/efi/`, kernel flat con `make flat`)
- Memoria fisica vera dalla mappa Multiboot/UEFI (bitmap frame),
  paging x86_64 con identity map 4 GB e nuove mappature 4 KB,
  heap del kernel con free e coalescenza
- Driver rete Intel e1000: MAC, anelli RX/TX, DHCP con IP vero
  mostrato nella barra in alto e in Remoto/Connect
- Driver disco AHCI in lettura (settore 0 letto e verificato in QEMU)
- Framebuffer
  1024×768×32 con pitch corretto, doppio buffer
- GDT/IDT/PIC, timer PIT 100 Hz, tastiera PS/2 con coda eventi e layout
  italiano, mouse PS/2 con pacchetti firmati corretti
- Heap del kernel, log seriale COM1, schermata di panic con dettagli
- Orologio RTC con data e ora

## In arrivo (roadmap)
Alfa 0.3: processi ring-3, filesystem, app native ELF e compatibilità
Linux → Windows → macOS, con emulazione ARM. Dettagli in ROADMAP.md.

## Compilare alfa 0.3

Servono `nasm`, `gcc` con supporto 32 bit, `grub-mkrescue` e QEMU:

```bash
cd "alfa 0.3"
make        # crea grafite-os.iso
make run    # avvia in QEMU
```
