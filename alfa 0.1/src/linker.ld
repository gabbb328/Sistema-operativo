ENTRY(_start)

SECTIONS
{
	. = 1M;

	/* L'header Multiboot deve stare nei primi 8 KB del file:
	   niente sezioni orfane (build-id, eh_frame) prima di .text. */
	.text BLOCK(4K) : ALIGN(4K)
	{
		*(.multiboot)
		*(.text*)
	}

	.rodata BLOCK(4K) : ALIGN(4K)
	{
		*(.rodata*)
	}

	.data BLOCK(4K) : ALIGN(4K)
	{
		*(.data*)
	}

	.bss BLOCK(4K) : ALIGN(4K)
	{
		*(COMMON)
		*(.bss*)
	}

	/DISCARD/ :
	{
		*(.note*)
		*(.eh_frame*)
		*(.comment)
	}
}
