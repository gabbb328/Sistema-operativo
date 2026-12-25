# Grafite OS alfa 0.1

Sistema operativo da zero (kernel x86 32 bit) con desktop stile macOS.

## Compilare ed eseguire

Servono `nasm`, `gcc` con supporto 32 bit (`gcc-multilib` su Ubuntu),
`grub-mkrescue` (`grub-pc-bin`, `xorriso`) e QEMU.

```bash
make          # crea grafite-os.iso
make run      # avvia in QEMU con log seriale nel terminale
make clean
```

## Cosa funziona in questa versione

- Setup iniziale (nome utente + password, anche con Invio) e blocco schermo
  con Esc, menu Grafite OS o pulsante in Impostazioni.
- Desktop stile macOS: barra menu, dock con indicatori e ingrandimento al
  passaggio del mouse, icone sul desktop, 4 sfondi a tema.
- Finestre vere: focus, ordine, chiudi/minimizza/massimizza con i pulsanti
  rosso/giallo/verde, trascinamento dalla barra del titolo, Tab per passare
  da una finestra all'altra.
- App interne: Finder (filesystem in memoria), Terminale (`aiuto` per i
  comandi), Note, Calcolatrice, Monitor con dati veri di sistema, Impostazioni, Info.
- Timer, log di boot su porta seriale, schermata di panic in caso di
  eccezione CPU.

## Cosa non c'è ancora

Processi separati, filesystem su disco, rete e caricamento di app esterne
(Linux/Windows/macOS): sono i prossimi passi in `../ROADMAP.md`.

Tutte le funzioni sono elencate nel [README principale](../README.md), aggiornato a ogni modifica.
