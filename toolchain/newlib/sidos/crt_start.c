/*
 * C runtime start up for sid_os, called from _start in crt0.S.
 */
#include <stdlib.h>

extern char **environ;
extern int main (int argc, char **argv, char **envp);
extern void __libc_init_array (void);
extern void __libc_fini_array (void);

void __sidos_crt_start (void) __attribute__ ((noreturn));

void
__sidos_crt_start (void)
{
  /* Put the FPU and SSE unit into their default state */
  unsigned int mxcsr = 0x1f80;
  __asm__ volatile ("fninit");
  __asm__ volatile ("ldmxcsr %0" : : "m" (mxcsr));

  /* The kernel does not pass arguments or an environment yet */
  static char program_name[] = "sidos";
  static char *argv[] = { program_name, NULL };

  atexit (__libc_fini_array);
  __libc_init_array ();

  exit (main (1, argv, environ));
}
