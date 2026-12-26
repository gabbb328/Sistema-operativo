# Grafite OS alfa 0.2 - bootloader UEFI
# Richiede clang + lld (oppure x86_64-w64-mingw32-gcc, vedi README).
CLANG ?= clang
LLD   ?= ld.lld

CFLAGS = -target x86_64-unknown-windows -ffreestanding -fshort-wchar \
         -mno-red-zone -fno-stack-protector -fno-builtin \
         -Wall -Wextra -O2 -c

all: BOOTX64.EFI

main.o: main.c
	$(CLANG) $(CFLAGS) main.c -o main.o

BOOTX64.EFI: main.o
	$(LLD) -flavor link /subsystem:efi_application /entry:efi_main \
	       /out:BOOTX64.EFI main.o

# Kernel di prova minimo (NON e' il kernel vero): seriale + rettangolo
test/grafite-test.bin: test/test-kernel.s
	nasm -f bin test/test-kernel.s -o test/grafite-test.bin

# Immagine ESP FAT con bootloader + kernel di prova come \grafite.bin
esp.img: BOOTX64.EFI test/grafite-test.bin
	dd if=/dev/zero of=esp.img bs=1M count=64 status=none
	mformat -i esp.img -F ::
	mmd -i esp.img ::EFI ::EFI/BOOT
	mcopy -i esp.img BOOTX64.EFI ::EFI/BOOT/BOOTX64.EFI
	mcopy -i esp.img test/grafite-test.bin ::grafite.bin

# ESP con il kernel vero (make flat in alfa 0.2/)
esp-real.img: BOOTX64.EFI
	dd if=/dev/zero of=esp-real.img bs=1M count=64 status=none
	mformat -i esp-real.img -F ::
	mmd -i esp-real.img ::EFI ::EFI/BOOT
	mcopy -i esp-real.img BOOTX64.EFI ::EFI/BOOT/BOOTX64.EFI
	mcopy -i esp-real.img ../build/grafite-flat.bin ::grafite.bin

OVMF_CODE ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS ?= /usr/share/OVMF/OVMF_VARS_4M.fd

run-test: esp.img
	cp $(OVMF_VARS) /tmp/grafite-ovmf-vars.fd
	qemu-system-x86_64 -machine q35 -m 256 \
	  -drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,file=/tmp/grafite-ovmf-vars.fd \
	  -drive format=raw,file=esp.img \
	  -serial stdio -display none

clean:
	rm -f main.o BOOTX64.EFI esp.img esp-real.img test/grafite-test.bin

.PHONY: all run-test clean
