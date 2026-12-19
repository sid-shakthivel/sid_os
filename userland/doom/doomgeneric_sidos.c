/*
 * doomgeneric platform layer for sid_os.
 *
 * Video: like the terminal, Doom creates a window with create_window. Each
 * frame is handed over with copy_to_win_buffer, then paint_string repaints
 * the window on screen. copy_to_win_buffer fills the area below the 20 pixel
 * title bar, so the window is the frame plus the title bar. Doom always
 * renders at 320x200; doomgeneric scales that up by a whole number to
 * DOOMGENERIC_RESX x DOOMGENERIC_RESY (see SCALE in the Makefile).
 *
 * Input: the kernel only reports key presses (no releases, and only keys
 * that translate to a character, plus Esc/Ctrl/Alt/Enter which carry their
 * scancode). Releases are synthesised: movement keys stay down until the
 * host's key repeat stops arriving, other keys are released after a moment.
 *
 * Files: the IWAD is linked into the executable (see wad.S) and registered
 * with the C library's in-memory file system, because the kernel's FAT
 * driver cannot read files larger than one cluster yet. Saves and the config
 * file go to RAM files, so they last until Doom exits.
 *
 * Timing: gettimeofday() from the newlib port (TSC based).
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sidos.h>
#include <sys/time.h>

#include "doomgeneric.h"
#include "doomkeys.h"

#define SCREEN_WIDTH 1024
#define SCREEN_HEIGHT 768
#define TOP_BAR_HEIGHT 30 /* kernel/src/gfx/bar.rs */

#define TITLE_HEIGHT SIDOS_WINDOW_TITLE_HEIGHT
#define TITLE_COLOUR 0x232422 /* kernel/src/gfx/window.rs */
#define WINDOW_WIDTH DOOMGENERIC_RESX
#define WINDOW_HEIGHT (DOOMGENERIC_RESY + TITLE_HEIGHT)

#if WINDOW_WIDTH > SCREEN_WIDTH || WINDOW_HEIGHT > SCREEN_HEIGHT - TOP_BAR_HEIGHT
#error "The Doom window does not fit on the screen: lower SCALE"
#endif

/* How long synthesised key presses last (see the comment at the top) */
#define HOLD_FIRST_MS 550  /* longer than the host's initial repeat delay */
#define HOLD_REPEAT_MS 200 /* longer than the host's repeat interval */
#define HOLD_TAP_MS 80     /* a few tics, so Doom always sees the press */

#define EVENT_POLL_MS 2

extern const unsigned char sidos_doom_wad[];
extern const unsigned char sidos_doom_wad_end[];

static int window_id = -1;
static char window_name[] = "DOOM";

/* ------------------------------------------------------------------------ */
/* Keyboard                                                                 */
/* ------------------------------------------------------------------------ */

#define KEY_QUEUE_SIZE 64
#define MAX_HELD_KEYS 16

static struct
{
  uint8_t pressed;
  uint8_t key;
} key_queue[KEY_QUEUE_SIZE];
static unsigned key_queue_read, key_queue_write;

static struct
{
  uint8_t key;
  uint32_t release_at;
} held_keys[MAX_HELD_KEYS];
static int held_count;

static uint32_t last_poll_ms;

static void
queue_key (int pressed, uint8_t key)
{
  unsigned next = (key_queue_write + 1) % KEY_QUEUE_SIZE;
  if (next == key_queue_read)
    return; /* full: drop */
  key_queue[key_queue_write].pressed = pressed;
  key_queue[key_queue_write].key = key;
  key_queue_write = next;
}

/* Returns the Doom key for a PS/2 set 1 scancode, and whether it is held */
static uint8_t
translate_key (uint8_t scancode, uint8_t character, int *is_held)
{
  *is_held = 1;
  switch (scancode)
    {
    case 0x11: return KEY_UPARROW;    /* W */
    case 0x1F: return KEY_DOWNARROW;  /* S */
    case 0x1E: return KEY_LEFTARROW;  /* A */
    case 0x20: return KEY_RIGHTARROW; /* D */
    case 0x10: return KEY_STRAFE_L;   /* Q */
    case 0x12: return KEY_STRAFE_R;   /* E */
    case 0x1D: return KEY_FIRE;       /* Ctrl */
    case 0x21: return KEY_FIRE;       /* F */
    case 0x13: return KEY_RSHIFT;     /* R: run */
    case 0x38: return KEY_RALT;       /* Alt: strafe modifier */
    }

  *is_held = 0;
  switch (scancode)
    {
    case 0x01: return KEY_ESCAPE;
    case 0x1C: return KEY_ENTER;
    case 0x39: return KEY_USE; /* Space */
    case 0x0F: return KEY_TAB;
    case 0x0E: return KEY_BACKSPACE;
    }

  if (isprint (character))
    return (uint8_t) tolower (character);

  return 0;
}

static void
press_key (uint8_t scancode, uint8_t character, uint32_t now)
{
  int is_held;
  uint8_t key = translate_key (scancode, character, &is_held);
  if (key == 0)
    return;

  /* Repeated presses are passed on too: menus rely on key repeat */
  queue_key (1, key);

  for (int i = 0; i < held_count; i++)
    if (held_keys[i].key == key)
      {
        held_keys[i].release_at = now + (is_held ? HOLD_REPEAT_MS : HOLD_TAP_MS);
        return;
      }

  if (held_count < MAX_HELD_KEYS)
    {
      held_keys[held_count].key = key;
      held_keys[held_count].release_at
          = now + (is_held ? HOLD_FIRST_MS : HOLD_TAP_MS);
      held_count++;
    }
}

static void
release_expired_keys (uint32_t now)
{
  for (int i = 0; i < held_count;)
    {
      if ((int32_t) (now - held_keys[i].release_at) >= 0)
        {
          queue_key (0, held_keys[i].key);
          held_keys[i] = held_keys[--held_count];
        }
      else
        i++;
    }
}

static void
poll_events (void)
{
  uint32_t now = DG_GetTicksMs ();
  if (now - last_poll_ms < EVENT_POLL_MS)
    return;
  last_poll_ms = now;

  Event *event = get_event ();
  if (event != NULL && (event->flags & SIDOS_EVENT_KEY_PRESSED))
    press_key (event->scancode, event->character, now);

  release_expired_keys (now);
}

/* ------------------------------------------------------------------------ */
/* doomgeneric interface                                                    */
/* ------------------------------------------------------------------------ */

void
DG_Init (void)
{
  int y = (SCREEN_HEIGHT - WINDOW_HEIGHT) / 2;
  if (y < TOP_BAR_HEIGHT)
    y = TOP_BAR_HEIGHT;

  static Window window;
  window.x = (SCREEN_WIDTH - WINDOW_WIDTH) / 2;
  window.y = y;
  window.width = WINDOW_WIDTH;
  window.height = WINDOW_HEIGHT;
  window.colour = TITLE_COLOUR; /* hidden by the first frame */
  window.name = window_name;

  window_id = create_window (&window, true);
  printf ("DG_Init: %dx%d window %d\n", WINDOW_WIDTH, WINDOW_HEIGHT, window_id);
}

void
DG_DrawFrame (void)
{
  copy_to_win_buffer (window_id, DG_ScreenBuffer);

  /* An empty string draws nothing but still repaints the window */
  paint_string ("", window_id, 0, 0);

  poll_events ();
}

void
DG_SleepMs (uint32_t ms)
{
  uint32_t start = DG_GetTicksMs ();
  while (DG_GetTicksMs () - start < ms)
    {
      poll_events ();
      __asm__ volatile ("pause");
    }
}

uint32_t
DG_GetTicksMs (void)
{
  struct timeval now;
  gettimeofday (&now, NULL);
  return (uint32_t) (now.tv_sec * 1000 + now.tv_usec / 1000);
}

int
DG_GetKey (int *pressed, unsigned char *key)
{
  poll_events ();

  if (key_queue_read == key_queue_write)
    return 0;

  *pressed = key_queue[key_queue_read].pressed;
  *key = key_queue[key_queue_read].key;
  key_queue_read = (key_queue_read + 1) % KEY_QUEUE_SIZE;
  return 1;
}

void
DG_SetWindowTitle (const char *new_title)
{
  /* The kernel has no way to rename a window */
  (void) new_title;
}

int
main (void)
{
  sidos_memfs_add ("doom1.wad", sidos_doom_wad,
                   (size_t) (sidos_doom_wad_end - sidos_doom_wad));

  static char *args[] = { "doom", "-iwad", "doom1.wad", NULL };
  doomgeneric_Create (3, args);

  for (;;)
    doomgeneric_Tick ();
}
