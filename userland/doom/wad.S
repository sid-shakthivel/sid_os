/*
 * Links the IWAD into the executable as read-only data. WAD_PATH is set by
 * the Makefile.
 */
        .section .rodata.sidos_doom_wad, "a", @progbits
        .balign 16
        .global sidos_doom_wad
sidos_doom_wad:
        .incbin WAD_PATH
        .global sidos_doom_wad_end
sidos_doom_wad_end:

        .section .note.GNU-stack, "", @progbits
