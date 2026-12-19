/*
 * Linker script for sid_os user programs.
 *
 * The kernel's ELF loader (kernel/src/multitask/elf.rs) gives every PT_LOAD
 * segment its own freshly allocated pages, so segments must start on a page
 * boundary and must never share a page. It also always starts execution at
 * 0x8000000 rather than at the ELF entry point, so _start (crt0.o, section
 * .text.sidos_start) has to be the very first thing in the image.
 */
OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)

PHDRS
{
    text PT_LOAD;
    data PT_LOAD;
}

SECTIONS
{
    . = 0x8000000;

    .text : ALIGN(4K)
    {
        KEEP(*(.text.sidos_start))
        *(.text .text.* .gnu.linkonce.t.*)
    } :text

    .rodata : ALIGN(16)
    {
        *(.rodata .rodata.* .gnu.linkonce.r.*)
    } :text

    .eh_frame : ALIGN(8)
    {
        KEEP(*(.eh_frame))
    } :text

    /* Everything writable starts on a new page in its own segment */
    . = ALIGN(4K);

    .preinit_array :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } :data

    .init_array :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array .ctors))
        PROVIDE_HIDDEN(__init_array_end = .);
    } :data

    .fini_array :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
        KEEP(*(.fini_array .dtors))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } :data

    .data :
    {
        *(.data .data.* .gnu.linkonce.d.*)
        *(.got .got.plt)
    } :data

    .bss : ALIGN(16)
    {
        __bss_start = .;
        *(.bss .bss.* .gnu.linkonce.b.*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    } :data

    . = ALIGN(4K);
    _end = .;
    PROVIDE(end = .);

    /DISCARD/ :
    {
        *(.comment)
        *(.note .note.*)
        *(.tbss .tdata)
    }
}
