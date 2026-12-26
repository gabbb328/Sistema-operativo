ENTRY(_start)
SECTIONS
{
    . = 0x40000000;
    .text : { *(.text.boot) *(.text*) }
    . = ALIGN(4096);
    .rodata : { *(.rodata*) }
    .data : { *(.data*) }
    .user : { *(.user*) }
    . = ALIGN(4096);
    .bss . : {
        __bss_start = .;
        *(COMMON) *(.bss*)
        . = ALIGN(16);
        __bss_end = .;
    }
    __kernel_end = .;
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
