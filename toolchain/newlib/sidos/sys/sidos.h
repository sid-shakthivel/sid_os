/*
 * sid_os specific system calls (windowing, events and IPC).
 *
 * Installed as <sys/sidos.h>. The structures below must match the #[repr(C)]
 * structures in the kernel:
 *   Window  <-> kernel/src/gfx/window.rs     SimpleWindow
 *   Event   <-> kernel/src/utils/event.rs    Event
 *   Message <-> kernel/src/multitask/process.rs Message
 */
#ifndef _SYS_SIDOS_H
#define _SYS_SIDOS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Height of the title bar the kernel draws at the top of every window */
#define SIDOS_WINDOW_TITLE_HEIGHT 20

typedef enum
{
  TEXT_MSG,
  CMD_MSG,
  STATUS_MSG,
  ERROR_MSG,
  CONTROL_MSG
} MessageType;

typedef struct
{
  uint64_t sender_pid;
  uint64_t receiver_pid;
  const unsigned char *message;
  uint64_t length;
  uint64_t m_type;
} Message;

typedef struct Window
{
  uint16_t x;
  uint16_t y;
  uint16_t width;
  uint16_t height;
  uint32_t colour;
  const char *name; /* must stay valid while the window exists */
} Window;

/* Event flags */
#define SIDOS_EVENT_KEY_PRESSED 0x01
#define SIDOS_EVENT_MOUSE_LEFT 0x02
#define SIDOS_EVENT_MOUSE_RIGHT 0x04

typedef struct Event
{
  uint8_t flags;
  uint8_t scancode;  /* PS/2 scancode set 1 make code */
  uint8_t character; /* translated ASCII character (0 if none) */
  uint64_t mouse_x;  /* usize in the kernel */
  uint64_t mouse_y;
} Event;

/* Returns the new window id */
int create_window (Window *new_window, bool should_repaint);

/*
 * Returns the most recent input event. The pointer refers to kernel memory
 * and is overwritten by the next call, so copy anything you need.
 */
Event *get_event (void);

/* Draws a string into a window and repaints the whole window on screen */
int paint_string (const char *str, int wid, int x, int y);

/*
 * Copies width * (height - SIDOS_WINDOW_TITLE_HEIGHT) pixels (0x00RRGGBB)
 * into the window's back buffer, starting at the very top of the window (the
 * title bar row). This does not repaint the screen: call paint_string
 * afterwards to do so.
 */
int copy_to_win_buffer (int wid, const uint32_t *buffer);

int send_message (Message *message);

/* Returns NULL when there is no message (the process is marked blocked) */
Message *receive_message (void);

/*
 * Registers a read-only in-memory file which open(), stat() and fopen() will
 * then find. Paths are matched case-insensitively, ignoring any leading "./"
 * or "/". Returns 0 on success, -1 if the table is full.
 */
int sidos_memfs_add (const char *path, const void *data, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* _SYS_SIDOS_H */
