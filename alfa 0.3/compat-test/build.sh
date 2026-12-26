#!/bin/sh
# Costruisce i tre hello di prova per i caricatori compatibilita'.
set -e
cd "$(dirname "$0")"
# Linux/Grafite: ELF64 statico nostdlib
gcc -nostdlib -static -o hello_linux hello_linux.s
# Windows: PE32+ con import kernel32 (clang + lld-link)
clang -target x86_64-pc-windows-msvc -c hello_windows.c -o hello_windows.obj
ld.lld -flavor link /def:kernel32.def /out:kernel32.dll /implib:kernel32.lib /machine:x64 /dll
ld.lld -flavor link /subsystem:console /entry:mainCRTStartup /machine:x64 \
    /dynamicbase /out:hello_windows.exe hello_windows.obj kernel32.lib
# macOS: Mach-O 64 statico nostdlib (clang + ld64.lld)
clang -target x86_64-apple-darwin -nostdlib -Wl,-e,_start \
    -o hello_macos hello_macos.s -fuse-ld=lld
rm -f kernel32.dll hello_windows.obj
echo "OK: hello_linux hello_windows.exe hello_macos"
