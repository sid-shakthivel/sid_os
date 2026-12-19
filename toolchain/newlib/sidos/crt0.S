/*
 * Program entry point for sid_os.
 *
 * The kernel jumps to the fixed address 0x8000000 (USER_PROCESS_START_ADDRESS)
 * rather than the ELF entry point, so _start lives in its own section which
 * the sid_os linker script (sidos.ld) places first in .text.
 *
 * The kernel only gives each process a single 4 KiB page of stack with
 * nothing mapped below it, so switch to a larger stack in .bss straight away.
 */

#define SIDOS_STACK_SIZE (512 * 1024)

        .section .text.sidos_start, "ax", @progbits
        .global _start
        .type _start, @function
_start:
        leaq    __sidos_stack_top(%rip), %rsp
        andq    $-16, %rsp
        xorl    %ebp, %ebp
        call    __sidos_crt_start
1:      pause
        jmp     1b
        .size _start, . - _start

/* newlib's __libc_init_array/__libc_fini_array call these */
        .text
        .global _init
        .type _init, @function
_init:
        ret
        .size _init, . - _init

        .global _fini
        .type _fini, @function
_fini:
        ret
        .size _fini, . - _fini

        .bss
        .balign 16
        .global __sidos_stack_bottom
__sidos_stack_bottom:
        .skip   SIDOS_STACK_SIZE
        .global __sidos_stack_top
__sidos_stack_top:

        .section .note.GNU-stack, "", @progbits
