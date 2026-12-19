/*
 * sid_os windowing, input and IPC system calls (see <sys/sidos.h>).
 */
#include "sys/sidos.h"
#include "sidos_syscall.h"

int
create_window (Window *new_window, bool should_repaint)
{
  (void) should_repaint; /* the kernel always repaints */
  return (int) __sidos_syscall1 (SIDOS_SYS_CREATE_WINDOW, new_window);
}

Event *
get_event (void)
{
  return (Event *) __sidos_syscall0 (SIDOS_SYS_GET_EVENT);
}

int
paint_string (const char *str, int wid, int x, int y)
{
  return (int) __sidos_syscall5 (SIDOS_SYS_PAINT_STRING, (long) str, wid, 0,
                                 x, y);
}

int
copy_to_win_buffer (int wid, const uint32_t *buffer)
{
  return (int) __sidos_syscall2 (SIDOS_SYS_COPY_TO_WINDOW, wid, buffer);
}

int
send_message (Message *message)
{
  return (int) __sidos_syscall1 (SIDOS_SYS_SEND_MESSAGE, message);
}

Message *
receive_message (void)
{
  long result = __sidos_syscall0 (SIDOS_SYS_RECEIVE_MESSAGE);
  return result == -1 ? NULL : (Message *) result;
}
