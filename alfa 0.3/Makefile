CC = gcc
AS = nasm
CFLAGS = -m64 -mno-red-zone -mcmodel=large -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables
LDFLAGS = -m64 -T src/linker.ld -ffreestanding -O2 -nostdlib -no-pie -Wl,--build-id=none
C_SRCS = $(wildcard src/*.c)
ASM_SRCS = src/boot.s src/gdt_flush.s src/idt_flush.s src/interrupt.s src/proc_asm.s
OBJS = $(patsubst src/%.c,build/%.o,$(C_SRCS)) $(patsubst src/%.s,build/%.o,$(ASM_SRCS))
ISO = grafite-os.iso
all: $(ISO)
build:
	mkdir -p build iso/boot/grub
build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/%.o: src/%.s | build
	$(AS) -f elf64 $< -o $@
build/grafite.bin: $(OBJS) src/linker.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)
$(ISO): build/grafite.bin | build
	cp build/grafite.bin iso/boot/grafite.bin
	printf 'set timeout=0\nset default=0\nmenuentry "Grafite OS alfa 0.3" {\n\tmultiboot /boot/grafite.bin\n\tboot\n}\n' > iso/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) iso
flat: build/grafite.bin
	objcopy -O binary build/grafite.bin build/grafite-flat.bin
	@nm build/grafite.bin | grep _start_uefi
run: $(ISO)
	qemu-system-x86_64 -cdrom $(ISO) -m 512M -serial stdio -netdev user,id=net0 -device e1000,netdev=net0
clean:
	rm -rf build iso $(ISO)
.PHONY: all run clean
