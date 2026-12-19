/*
 * newlib system call layer for sid_os.
 *
 * newlib's libc/syscalls (read, open, ...) call libc/reent (_read_r, ...),
 * which in turn call the underscore functions defined here.
 *
 * File descriptors are owned by this layer rather than handed straight
 * through to the kernel, because the kernel's file API currently has a few
 * rough edges that userland can paper over:
 *   - read()/write() never advance the kernel's file offset, so this layer
 *     keeps the offset itself and seeks before every transfer
 *   - read() returns odd values and happily reads past the end of a file, so
 *     transfers are clamped to the file size here
 *   - lseek() panics on negative offsets, so only absolute seeks are sent
 *   - open() panics on O_CREAT, and the VFS has no notion of a working
 *     directory, so only absolute paths are passed to the kernel
 *   - reading stdin panics, so fd 0 reads as end-of-file
 *
 * On top of that there is a small in-memory file system (memfs), checked
 * before the kernel:
 *   - programs can register read-only blobs with sidos_memfs_add()
 *     (see <sys/sidos.h>), e.g. data files linked into the executable
 *   - creating a file with a relative path makes a RAM file, which can be
 *     written, read back, renamed and unlinked, but disappears when the
 *     program exits
 */
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/fcntl.h>
#include <sys/times.h>
#include <sys/errno.h>
#include <sys/time.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <unistd.h>

#include "sys/sidos.h"
#include "sidos_syscall.h"

#undef errno
extern int errno;

/* ------------------------------------------------------------------------ */
/* In-memory files                                                          */
/* ------------------------------------------------------------------------ */

#define SIDOS_MEMFS_MAX 32
#define SIDOS_MEMFS_PATH_MAX 128

struct memfs_entry
{
  int in_use;
  int unlinked;   /* removed from the namespace, freed on last close */
  int writable;   /* RAM file (data is owned) vs registered blob */
  int open_count;
  char path[SIDOS_MEMFS_PATH_MAX];
  unsigned char *data;
  size_t size;
  size_t capacity;
};

static struct memfs_entry memfs[SIDOS_MEMFS_MAX];

static const char *
memfs_normalise (const char *path)
{
  for (;;)
    {
      if (path[0] == '/')
        path++;
      else if (path[0] == '.' && path[1] == '/')
        path += 2;
      else
        return path;
    }
}

static struct memfs_entry *
memfs_find (const char *path)
{
  path = memfs_normalise (path);
  for (int i = 0; i < SIDOS_MEMFS_MAX; i++)
    if (memfs[i].in_use && !memfs[i].unlinked
        && strcasecmp (memfs[i].path, path) == 0)
      return &memfs[i];
  return NULL;
}

static struct memfs_entry *
memfs_create (const char *path, const void *data, size_t size, int writable)
{
  path = memfs_normalise (path);
  if (strlen (path) >= SIDOS_MEMFS_PATH_MAX)
    {
      errno = ENAMETOOLONG;
      return NULL;
    }

  for (int i = 0; i < SIDOS_MEMFS_MAX; i++)
    if (!memfs[i].in_use)
      {
        struct memfs_entry *entry = &memfs[i];
        memset (entry, 0, sizeof (*entry));
        entry->in_use = 1;
        entry->writable = writable;
        strcpy (entry->path, path);
        entry->data = (unsigned char *) data;
        entry->size = size;
        entry->capacity = writable ? 0 : size;
        return entry;
      }

  errno = ENOSPC;
  return NULL;
}

static void
memfs_release (struct memfs_entry *entry)
{
  if (entry->unlinked && entry->open_count == 0)
    {
      if (entry->writable)
        free (entry->data);
      memset (entry, 0, sizeof (*entry));
    }
}

static int
memfs_reserve (struct memfs_entry *entry, size_t size)
{
  if (size <= entry->capacity)
    return 0;

  size_t capacity = entry->capacity ? entry->capacity : 4096;
  while (capacity < size)
    capacity *= 2;

  unsigned char *data = realloc (entry->data, capacity);
  if (data == NULL)
    {
      errno = ENOSPC;
      return -1;
    }

  memset (data + entry->capacity, 0, capacity - entry->capacity);
  entry->data = data;
  entry->capacity = capacity;
  return 0;
}

int
sidos_memfs_add (const char *path, const void *data, size_t size)
{
  struct memfs_entry *existing = memfs_find (path);
  if (existing != NULL)
    {
      existing->unlinked = 1;
      memfs_release (existing);
    }
  return memfs_create (path, data, size, 0) == NULL ? -1 : 0;
}

/* ------------------------------------------------------------------------ */
/* File descriptor table                                                    */
/* ------------------------------------------------------------------------ */

#define SIDOS_MAX_FDS 64

enum fd_kind
{
  FD_FREE = 0,
  FD_CONSOLE, /* 0, 1, 2: stdout/stderr go to the serial port */
  FD_KERNEL,  /* a file in the kernel VFS */
  FD_MEMORY   /* a memfs file */
};

struct sidos_fd
{
  enum fd_kind kind;
  int flags;
  off_t offset;
  long kernel_fd;               /* FD_KERNEL */
  off_t kernel_size;            /* FD_KERNEL */
  struct memfs_entry *entry;    /* FD_MEMORY */
};

static struct sidos_fd fd_table[SIDOS_MAX_FDS] = {
  [0] = { FD_CONSOLE, O_RDONLY, 0, 0, 0, NULL },
  [1] = { FD_CONSOLE, O_WRONLY, 0, 1, 0, NULL },
  [2] = { FD_CONSOLE, O_WRONLY, 0, 2, 0, NULL },
};

static struct sidos_fd *
get_fd (int fd)
{
  if (fd < 0 || fd >= SIDOS_MAX_FDS || fd_table[fd].kind == FD_FREE)
    {
      errno = EBADF;
      return NULL;
    }
  return &fd_table[fd];
}

static int
alloc_fd (void)
{
  for (int i = 0; i < SIDOS_MAX_FDS; i++)
    if (fd_table[i].kind == FD_FREE)
      return i;
  errno = EMFILE;
  return -1;
}

static off_t
file_size (struct sidos_fd *file)
{
  return file->kind == FD_MEMORY ? (off_t) file->entry->size
                                 : file->kernel_size;
}

/* ------------------------------------------------------------------------ */
/* Kernel file helpers                                                      */
/* ------------------------------------------------------------------------ */

static long
kernel_seek_set (long kernel_fd, off_t offset)
{
  return __sidos_syscall3 (SIDOS_SYS_LSEEK, SEEK_SET, offset, kernel_fd);
}

static long
kernel_seek_end (long kernel_fd)
{
  return __sidos_syscall3 (SIDOS_SYS_LSEEK, SEEK_END, 0, kernel_fd);
}

/* ------------------------------------------------------------------------ */
/* Files                                                                    */
/* ------------------------------------------------------------------------ */

static int
open_memory (struct memfs_entry *entry, int flags)
{
  int accmode = flags & O_ACCMODE;

  if (!entry->writable && (accmode != O_RDONLY || (flags & O_TRUNC)))
    {
      errno = EROFS;
      return -1;
    }

  int fd = alloc_fd ();
  if (fd < 0)
    return -1;

  if (flags & O_TRUNC)
    entry->size = 0;

  entry->open_count++;
  fd_table[fd] = (struct sidos_fd){ .kind = FD_MEMORY,
                                    .flags = flags,
                                    .offset = 0,
                                    .entry = entry };
  return fd;
}

int
_open (const char *path, int flags, ...)
{
  /* The optional mode argument is ignored: there are no permissions */

  if (path == NULL || path[0] == '\0')
    {
      errno = ENOENT;
      return -1;
    }

  struct memfs_entry *entry = memfs_find (path);
  if (entry != NULL)
    {
      if ((flags & O_CREAT) && (flags & O_EXCL))
        {
          errno = EEXIST;
          return -1;
        }
      return open_memory (entry, flags);
    }

  if (path[0] != '/')
    {
      /* Relative paths only exist in memory: there is no working directory
         in the kernel's VFS */
      if (!(flags & O_CREAT))
        {
          errno = ENOENT;
          return -1;
        }

      entry = memfs_create (path, NULL, 0, 1);
      if (entry == NULL)
        return -1;

      int fd = open_memory (entry, flags);
      if (fd < 0)
        {
          entry->unlinked = 1;
          memfs_release (entry);
        }
      return fd;
    }

  /* The kernel cannot create files (and panics if asked to) */
  if (flags & O_CREAT)
    {
      errno = EROFS;
      return -1;
    }

  int fd = alloc_fd ();
  if (fd < 0)
    return -1;

  long kernel_fd = __sidos_syscall2 (SIDOS_SYS_OPEN, path, flags);
  if (kernel_fd < 0)
    {
      errno = ENOENT;
      return -1;
    }

  long size = kernel_seek_end (kernel_fd);
  kernel_seek_set (kernel_fd, 0);

  fd_table[fd] = (struct sidos_fd){ .kind = FD_KERNEL,
                                    .flags = flags,
                                    .offset = 0,
                                    .kernel_fd = kernel_fd,
                                    .kernel_size = size < 0 ? 0 : size };
  return fd;
}

int
_close (int fd)
{
  struct sidos_fd *file = get_fd (fd);
  if (file == NULL)
    return -1;

  if (file->kind == FD_KERNEL)
    __sidos_syscall1 (SIDOS_SYS_CLOSE, file->kernel_fd);

  if (file->kind == FD_MEMORY)
    {
      file->entry->open_count--;
      memfs_release (file->entry);
    }

  memset (file, 0, sizeof (*file));
  return 0;
}

_READ_WRITE_RETURN_TYPE
_read (int fd, void *buffer, size_t length)
{
  struct sidos_fd *file = get_fd (fd);
  if (file == NULL)
    return -1;

  if ((file->flags & O_ACCMODE) == O_WRONLY)
    {
      errno = EBADF;
      return -1;
    }

  if (file->kind == FD_CONSOLE)
    return 0; /* there is no keyboard-backed stdin yet */

  off_t size = file_size (file);
  if (file->offset >= size)
    return 0;

  if ((size_t) (size - file->offset) < length)
    length = (size_t) (size - file->offset);

  if (file->kind == FD_MEMORY)
    {
      memcpy (buffer, file->entry->data + file->offset, length);
    }
  else
    {
      kernel_seek_set (file->kernel_fd, file->offset);
      __sidos_syscall3 (SIDOS_SYS_READ, file->kernel_fd, buffer, length);
    }

  file->offset += length;
  return length;
}

_READ_WRITE_RETURN_TYPE
_write (int fd, const void *buffer, size_t length)
{
  struct sidos_fd *file = get_fd (fd);
  if (file == NULL)
    return -1;

  if ((file->flags & O_ACCMODE) == O_RDONLY)
    {
      errno = EBADF;
      return -1;
    }

  if (length == 0)
    return 0;

  if (file->kind == FD_CONSOLE)
    {
      __sidos_syscall3 (SIDOS_SYS_WRITE, file->kernel_fd, buffer, length);
      return length;
    }

  if (file->flags & O_APPEND)
    file->offset = file_size (file);

  if (file->kind == FD_MEMORY)
    {
      struct memfs_entry *entry = file->entry;
      size_t end = (size_t) file->offset + length;

      if (memfs_reserve (entry, end) < 0)
        return -1;

      memcpy (entry->data + file->offset, buffer, length);
      if (end > entry->size)
        entry->size = end;
    }
  else
    {
      kernel_seek_set (file->kernel_fd, file->offset);
      __sidos_syscall3 (SIDOS_SYS_WRITE, file->kernel_fd, buffer, length);
      if (file->offset + (off_t) length > file->kernel_size)
        file->kernel_size = file->offset + length;
    }

  file->offset += length;
  return length;
}

_off_t
_lseek (int fd, _off_t offset, int whence)
{
  struct sidos_fd *file = get_fd (fd);
  if (file == NULL)
    return -1;

  if (file->kind == FD_CONSOLE)
    {
      errno = ESPIPE;
      return -1;
    }

  off_t base;
  switch (whence)
    {
    case SEEK_SET:
      base = 0;
      break;
    case SEEK_CUR:
      base = file->offset;
      break;
    case SEEK_END:
      base = file_size (file);
      break;
    default:
      errno = EINVAL;
      return -1;
    }

  off_t new_offset = base + offset;
  if (new_offset < 0)
    {
      errno = EINVAL;
      return -1;
    }

  file->offset = new_offset;
  return new_offset;
}

static void
fill_stat (struct stat *st, mode_t mode, off_t size)
{
  memset (st, 0, sizeof (*st));
  st->st_mode = mode;
  st->st_size = size;
  st->st_nlink = 1;
  if (S_ISREG (mode))
    {
      st->st_blksize = 4096;
      st->st_blocks = (size + 511) / 512;
    }
}

int
_fstat (int fd, struct stat *st)
{
  struct sidos_fd *file = get_fd (fd);
  if (file == NULL)
    return -1;

  if (file->kind == FD_CONSOLE)
    fill_stat (st, S_IFCHR | 0620, 0);
  else if (file->kind == FD_MEMORY && file->entry->writable)
    fill_stat (st, S_IFREG | 0644, file_size (file));
  else
    fill_stat (st, S_IFREG | 0444, file_size (file));
  return 0;
}

int
_stat (const char *path, struct stat *st)
{
  struct memfs_entry *entry = memfs_find (path);
  if (entry == NULL)
    {
      /* The kernel has no stat call yet */
      errno = ENOENT;
      return -1;
    }

  fill_stat (st, S_IFREG | (entry->writable ? 0644 : 0444), entry->size);
  return 0;
}

int
_isatty (int fd)
{
  struct sidos_fd *file = get_fd (fd);
  if (file == NULL)
    return 0;

  if (file->kind == FD_CONSOLE)
    return 1;

  errno = ENOTTY;
  return 0;
}

int
_unlink (const char *path)
{
  struct memfs_entry *entry = memfs_find (path);
  if (entry == NULL)
    {
      errno = path[0] == '/' ? EROFS : ENOENT;
      return -1;
    }
  if (!entry->writable)
    {
      errno = EROFS;
      return -1;
    }

  entry->unlinked = 1;
  memfs_release (entry);
  return 0;
}

int
_rename (const char *old_path, const char *new_path)
{
  struct memfs_entry *entry = memfs_find (old_path);
  if (entry == NULL)
    {
      errno = ENOENT;
      return -1;
    }
  if (!entry->writable || new_path[0] == '/')
    {
      errno = EROFS;
      return -1;
    }

  new_path = memfs_normalise (new_path);
  if (strlen (new_path) >= SIDOS_MEMFS_PATH_MAX)
    {
      errno = ENAMETOOLONG;
      return -1;
    }

  struct memfs_entry *target = memfs_find (new_path);
  if (target == entry)
    return 0;
  if (target != NULL)
    {
      if (!target->writable)
        {
          errno = EROFS;
          return -1;
        }
      target->unlinked = 1;
      memfs_release (target);
    }

  strcpy (entry->path, new_path);
  return 0;
}

int
_link (const char *old_path, const char *new_path)
{
  (void) old_path;
  (void) new_path;
  errno = EMLINK;
  return -1;
}

int
mkdir (const char *path, mode_t mode)
{
  (void) path;
  (void) mode;
  errno = EROFS;
  return -1;
}

/* ------------------------------------------------------------------------ */
/* Processes                                                                */
/* ------------------------------------------------------------------------ */

void
_exit (int status)
{
  (void) status; /* the kernel has no way to report an exit status yet */
  __sidos_syscall0 (SIDOS_SYS_EXIT);

  /* The kernel only marks the process as terminated; it is removed at the
     next timer tick. Never return to the caller. */
  for (;;)
    __asm__ volatile ("pause");
}

int
_getpid (void)
{
  return (int) __sidos_syscall0 (SIDOS_SYS_GETPID);
}

int
_kill (int pid, int sig)
{
  if (pid == _getpid ())
    _exit (128 + sig);

  errno = ESRCH;
  return -1;
}

int
_fork (void)
{
  errno = EAGAIN;
  return -1;
}

int
_execve (const char *name, char *const argv[], char *const env[])
{
  (void) name;
  (void) argv;
  (void) env;
  errno = ENOMEM;
  return -1;
}

int
_wait (int *status)
{
  (void) status;
  errno = ECHILD;
  return -1;
}

/* ------------------------------------------------------------------------ */
/* Memory                                                                   */
/* ------------------------------------------------------------------------ */

/*
 * The kernel hands out physical page frames which are only usable because
 * the first 32 MiB of physical memory are identity mapped into every process
 * (see kernel/src/asm/boot.asm). Frames above that limit are not mapped, so
 * refuse them instead of faulting later.
 */
#define SIDOS_PAGE_SIZE 4096UL
#define SIDOS_IDENTITY_MAP_END 0x2000000UL
#define SIDOS_SBRK_CHUNK (1024UL * 1024UL)

static char *heap_chunk_start;
static char *heap_current;
static char *heap_end;

static int
heap_grow (size_t minimum)
{
  size_t size = minimum < SIDOS_SBRK_CHUNK ? SIDOS_SBRK_CHUNK : minimum;
  size = (size + SIDOS_PAGE_SIZE - 1) & ~(SIDOS_PAGE_SIZE - 1);

  unsigned long address = (unsigned long) __sidos_syscall1 (
      SIDOS_SYS_ALLOC_PAGES, size / SIDOS_PAGE_SIZE);

  if (address == 0 || address + size > SIDOS_IDENTITY_MAP_END)
    return -1;

  /* newlib's malloc assumes fresh memory from sbrk is zeroed */
  memset ((void *) address, 0, size);

  if ((char *) address == heap_end)
    {
      /* Contiguous with the current chunk, so just extend it */
      heap_end += size;
    }
  else
    {
      /* newlib's malloc copes with non-contiguous sbrk results */
      heap_chunk_start = (char *) address;
      heap_current = (char *) address;
      heap_end = (char *) address + size;
    }
  return 0;
}

void *
_sbrk (ptrdiff_t increment)
{
  if (heap_current == NULL && heap_grow (0) < 0)
    {
      errno = ENOMEM;
      return (void *) -1;
    }

  if (increment < 0)
    {
      if (heap_current + increment < heap_chunk_start)
        {
          errno = EINVAL;
          return (void *) -1;
        }
      char *previous = heap_current;
      heap_current += increment;
      return previous;
    }

  /* heap_grow either extends the current chunk or starts a new one which is
     at least `increment` bytes long, so there is room afterwards */
  if (heap_current + increment > heap_end
      && heap_grow ((size_t) increment) < 0)
    {
      errno = ENOMEM;
      return (void *) -1;
    }

  char *previous = heap_current;
  heap_current += increment;
  return previous;
}

/* ------------------------------------------------------------------------ */
/* Time                                                                     */
/* ------------------------------------------------------------------------ */

/*
 * There is no wall clock syscall yet, so the time of day is the time since
 * the clock was first used, starting at the Unix epoch.
 */
int
_gettimeofday (struct timeval *tv, void *tz)
{
  (void) tz;
  if (tv != NULL)
    {
      unsigned long long us = __sidos_uptime_us ();
      tv->tv_sec = us / 1000000ULL;
      tv->tv_usec = us % 1000000ULL;
    }
  return 0;
}

clock_t
_times (struct tms *buf)
{
  /* newlib's CLOCKS_PER_SEC is 1000 */
  clock_t ms = (clock_t) (__sidos_uptime_us () / 1000ULL);
  if (buf != NULL)
    {
      buf->tms_utime = ms;
      buf->tms_stime = 0;
      buf->tms_cutime = 0;
      buf->tms_cstime = 0;
    }
  return ms;
}
