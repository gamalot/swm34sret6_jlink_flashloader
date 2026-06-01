ENTRY(Init)

MEMORY
{
    RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

SECTIONS
{
    PrgCode :
    {
        . = ALIGN(4);
        KEEP(*(.text.Init))
        KEEP(*(.text.UnInit))
        KEEP(*(.text.EraseChip))
        KEEP(*(.text.EraseSector))
        KEEP(*(.text.ProgramPage))
        KEEP(*(.text.Verify))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > RAM

    PrgData :
    {
        . = ALIGN(4);
        *(.data*)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
    } > RAM

    DevDscr :
    {
        . = ALIGN(4);
        KEEP(*(DevDscr))
        KEEP(*(DevDscr*))
        . = ALIGN(4);
    } > RAM

    /DISCARD/ :
    {
        *(.comment*)
        *(.note*)
    }
}
