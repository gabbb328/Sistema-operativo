# compat-test

Tre programmi console veri per i caricatori di `src/compat.c`:

- `hello_linux` — ELF64 statico nostdlib, `write`+`exit` via syscall.
  Stampa "Ciao da Linux su Grafite OS!" ed esce 0.
- `hello_windows.exe` — PE32+ con import kernel32
  (GetStdHandle, WriteFile, ExitProcess), rilocazioni base presenti.
  Stampa "Ciao da Windows su Grafite OS!" ed esce 0.
- `hello_macos` — Mach-O 64 statico nostdlib, syscall Darwin
  write/exit. Stampa "Ciao da macOS su Grafite OS!" ed esce 0.

Ricostruisci con `./build.sh` (gcc, clang, ld.lld).
