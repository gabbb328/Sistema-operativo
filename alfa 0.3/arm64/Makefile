CC = aarch64-linux-gnu-gcc
CFLAGS = -ffreestanding -nostdlib -O2 -Wall -Wextra -mgeneral-regs-only
OBJS = boot.o vectors.o kernel.o user.o

all: grafite-arm64.elf

grafite-arm64.elf: $(OBJS) linker.ld
	aarch64-linux-gnu-ld -T linker.ld -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

run: grafite-arm64.elf
	qemu-system-aarch64 -machine virt -cpu cortex-a72 -m 512M \
		-kernel grafite-arm64.elf -serial stdio -display none \
		-device ramfb

clean:
	rm -f $(OBJS) grafite-arm64.elf

.PHONY: all run clean
