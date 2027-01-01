ENTRY(_entry16)

SECTIONS
{
    /* Carregado exatamente em 0x8000 pelo MBR (LBA 4096) e pelo BOOTX64.EFI */
    . = 0x8000;

    .text :
    {
        *(.text._start)
        *(.text .text.*)
    }

    .rodata : ALIGN(16)
    {
        *(.rodata .rodata.*)
    }

    .data : ALIGN(16)
    {
        *(.data .data.*)
    }

    /* BSS acima de 1 MiB: o buraco VGA 0xA0000-0xC0000 nao e RAM;
       buffers do FAT32 caiam nele e liam 0xFF (fydb nao gravava). */
    . = 0x100000;
    .bss : ALIGN(16)
    {
        __bss_start = .;
        *(COMMON)
        *(.bss .bss.*)
        __bss_end = .;
    }

    /* Page tables em 0x1800000 e pilha em 0x1900000 (kernel.asm):
       se o BSS crescer ate la, o build quebra em vez de boot loop. */
    ASSERT(__bss_end < 0x1800000, "BSS invadiu page tables (0x1800000)")

    /DISCARD/ :
    {
        *(.comment)
        *(.eh_frame)
        *(.note.*)
    }
}
