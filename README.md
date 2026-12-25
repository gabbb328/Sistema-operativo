# Grafite OS

Sistema operativo da zero di Gabriele, con grafica stile macOS.
Obiettivo a lungo termine: eseguire app Linux, Windows (anche ARM) e
macOS (Intel e Apple Silicon), un passo alla volta — vedi [ROADMAP.md](ROADMAP.md).

## Versioni

- **`alfa 0.1/`** — versione attuale: desktop stile macOS con barra menu e
  dock, window manager vero (focus, minimizza/massimizza, trascinamento),
  Finder, Terminale con comandi, Note, Calcolatrice, Monitor, Sicurezza, Emulatore, Impostazioni, Info,
  setup e blocco schermo. Compila con `make` e si prova con `make run` (QEMU).
- **`alfa 0.0/`** — prima versione: kernel x86 32 bit con due finestre
  incorporate, setup e blocco schermo.

## Compilare alfa 0.1

Servono `nasm`, `gcc` con supporto 32 bit, `grub-mkrescue` e QEMU:

```bash
cd "alfa 0.1"
make        # crea grafite-os.iso
make run    # avvia in QEMU
```
