/*
 * Raw system call interface for sid_os (internal to the newlib port).
 *
 * The kernel is entered with `int $0x80`. The syscall number goes in rax and
 * arguments in rbx, rcx, rdx, rsi, rdi (see kernel/src/multitask/syscalls.rs).
 * The kernel saves and restores every general purpose register except rax,
 * which carries the return value.
 */
#ifndef _SIDOS_SYSCALL_H
#define _SIDOS_SYSCALL_H

/* Syscall numbers, mirrored from kernel/src/multitask/syscalls.rs */
#define SIDOS_SYS_READ 0          /* rbx = fd, rcx = buffer, rdx = length          */
#define SIDOS_SYS_WRITE 1         /* rbx = fd, rcx = buffer, rdx = length          */
#define SIDOS_SYS_OPEN 2          /* rbx = path, rcx = flags                       */
#define SIDOS_SYS_CLOSE 3         /* rbx = fd                                      */
#define SIDOS_SYS_ALLOC_PAGES 8   /* rbx = page count, returns address             */
#define SIDOS_SYS_LSEEK 9         /* rbx = whence, rcx = offset, rdx = fd          */
#define SIDOS_SYS_FREE_PAGES 19   /* rbx = address, rcx = page count               */
#define SIDOS_SYS_EXIT 56         /*                                               */
#define SIDOS_SYS_GETPID 350      /*                                               */
#define SIDOS_SYS_ISATTY 351      /* rbx = fd                                      */
#define SIDOS_SYS_SEND_MESSAGE 352    /* rbx = Message *                           */
#define SIDOS_SYS_RECEIVE_MESSAGE 353 /* returns Message * or -1                   */
#define SIDOS_SYS_CREATE_WINDOW 354   /* rbx = Window *, returns wid               */
#define SIDOS_SYS_GET_EVENT 355       /* returns Event *                           */
#define SIDOS_SYS_PAINT_STRING 356    /* rbx = str, rcx = wid, rsi = x, rdi = y    */
#define SIDOS_SYS_COPY_TO_WINDOW 357  /* rbx = wid, rcx = uint32_t * pixels        */

static inline long
__sidos_syscall5 (long n, long b, long c, long d, long si, long di)
{
  long ret;
  __asm__ volatile ("int $0x80"
                    : "=a" (ret)
                    : "a" (n), "b" (b), "c" (c), "d" (d), "S" (si), "D" (di)
                    : "memory", "cc");
  return ret;
}

#define __sidos_syscall0(n) __sidos_syscall5 ((n), 0, 0, 0, 0, 0)
#define __sidos_syscall1(n, b) __sidos_syscall5 ((n), (long) (b), 0, 0, 0, 0)
#define __sidos_syscall2(n, b, c) \
  __sidos_syscall5 ((n), (long) (b), (long) (c), 0, 0, 0)
#define __sidos_syscall3(n, b, c, d) \
  __sidos_syscall5 ((n), (long) (b), (long) (c), (long) (d), 0, 0)

/* Internal helpers shared between the port's source files */
unsigned long long __sidos_uptime_us (void);

#endif /* _SIDOS_SYSCALL_H */
