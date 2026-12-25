CC = gcc
AS = nasm
CFLAGS = -m32 -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables
LDFLAGS = -m32 -T src/linker.ld -ffreestanding -O2 -nostdlib -no-pie -Wl,--build-id=none
C_SRCS = $(wildcard src/*.c)
ASM_SRCS = src/boot.s src/gdt_flush.s src/idt_flush.s src/interrupt.s
OBJS = $(patsubst src/%.c,build/%.o,$(C_SRCS)) $(patsubst src/%.s,build/%.o,$(ASM_SRCS))
ISO = grafite-os.iso
all: $(ISO)
build:
	mkdir -p build iso/boot/grub
build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/%.o: src/%.s | build
	$(AS) -f elf32 $< -o $@
build/grafite.bin: $(OBJS) src/linker.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)
$(ISO): build/grafite.bin | build
	cp build/grafite.bin iso/boot/grafite.bin
	printf 'set timeout=0\nset default=0\nmenuentry "Grafite OS alfa 0.1" {\n\tmultiboot /boot/grafite.bin\n\tboot\n}\n' > iso/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) iso
run: $(ISO)
	qemu-system-i386 -cdrom $(ISO) -m 256M -serial stdio
clean:
	rm -rf build iso $(ISO)
.PHONY: all run clean
