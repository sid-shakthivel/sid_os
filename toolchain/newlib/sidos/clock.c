/*
 * Monotonic clock for sid_os userland.
 *
 * The kernel does not expose a clock to userland yet, so time is measured
 * with the CPU's time stamp counter (rdtsc works in ring 3). Its frequency is
 * unknown (under QEMU TCG it is whatever the host counter runs at), so it is
 * calibrated against the kernel's timer interrupt instead.
 *
 * The PIT fires at SIDOS_PIT_HZ (kernel/src/interrupts/pit.rs) and every
 * tick runs the scheduler and repaints the clock in the top bar, which takes
 * the CPU away from us for a noticeable amount of time. Spinning on rdtsc
 * therefore shows a large jump once per tick, and the median distance
 * between those jumps is the number of TSC cycles per tick.
 *
 * This is a stopgap until the kernel grows a proper clock syscall.
 */
#include <stdint.h>
#include <unistd.h>

#include "sidos_syscall.h"

#define SIDOS_PIT_HZ 100ULL
#define CALIBRATION_EVENTS 48
#define CALIBRATION_MIN_TICKS 8
#define CALIBRATION_MAX_SPINS (1ULL << 30)
#define FALLBACK_TSC_HZ 1000000000ULL

static uint64_t tsc_hz;
static uint64_t tsc_base;

static inline uint64_t
rdtsc (void)
{
  uint32_t low, high;
  __asm__ volatile ("lfence\n\trdtsc" : "=a" (low), "=d" (high));
  return ((uint64_t) high << 32) | low;
}

static void
sort (uint64_t *values, int count)
{
  for (int i = 1; i < count; i++)
    {
      uint64_t value = values[i];
      int j = i - 1;
      while (j >= 0 && values[j] > value)
        {
          values[j + 1] = values[j];
          j--;
        }
      values[j + 1] = value;
    }
}

static uint64_t
calibration_failed (void)
{
  static const char message[]
      = "sidos: clock calibration failed, assuming a 1 GHz TSC\n";
  write (2, message, sizeof (message) - 1);
  return FALLBACK_TSC_HZ;
}

/*
 * Returns the TSC frequency in Hz.
 *
 * 1. Find the TSC's resolution: the smallest non-zero step between two reads
 *    (a few dozen cycles on hardware, 1000 under QEMU TCG which counts at
 *    1 GHz in whole microseconds).
 * 2. Spin and record every "gap" much larger than that: the CPU was taken
 *    away from us. This catches the timer ticks and some host noise.
 * 3. The timer handler is far slower than the noise (~400 us vs ~25 us under
 *    TCG with a debug kernel), so split the gaps at the largest jump in their
 *    sorted sizes and keep the large ones.
 * 4. The median distance between consecutive large gaps is one tick.
 */
static uint64_t
calibrate (void)
{
  uint64_t resolution = UINT64_MAX;
  uint64_t previous = rdtsc ();
  for (int i = 0; i < 100000; i++)
    {
      uint64_t now = rdtsc ();
      if (now != previous && now - previous < resolution)
        resolution = now - previous;
      previous = now;
    }
  if (resolution == UINT64_MAX)
    return calibration_failed ();

  uint64_t threshold = resolution * 16;
  uint64_t at[CALIBRATION_EVENTS], size[CALIBRATION_EVENTS];
  int events = 0;

  previous = rdtsc ();
  for (uint64_t spin = 0; spin < CALIBRATION_MAX_SPINS && events < CALIBRATION_EVENTS; spin++)
    {
      uint64_t now = rdtsc ();
      if (now - previous > threshold)
        {
          at[events] = now;
          size[events] = now - previous;
          events++;
        }
      previous = now;
    }
  if (events < CALIBRATION_EVENTS)
    return calibration_failed ();

  /* Find the split between noise and timer ticks */
  uint64_t sorted[CALIBRATION_EVENTS];
  for (int i = 0; i < events; i++)
    sorted[i] = size[i];
  sort (sorted, events);

  uint64_t split = 0;
  uint64_t best_ratio_x100 = 0;
  for (int i = 0; i + CALIBRATION_MIN_TICKS < events; i++)
    {
      uint64_t ratio_x100 = sorted[i + 1] * 100 / sorted[i];
      if (ratio_x100 > best_ratio_x100)
        {
          best_ratio_x100 = ratio_x100;
          split = sorted[i];
        }
    }
  /* If there is no clear jump, every gap is a timer tick */
  if (best_ratio_x100 < 200)
    split = 0;

  uint64_t intervals[CALIBRATION_EVENTS];
  int interval_count = 0;
  uint64_t last_tick = 0;
  for (int i = 0; i < events; i++)
    {
      if (size[i] <= split)
        continue;
      if (last_tick != 0)
        intervals[interval_count++] = at[i] - last_tick;
      last_tick = at[i];
    }
  if (interval_count < CALIBRATION_MIN_TICKS)
    return calibration_failed ();

  sort (intervals, interval_count);
  return intervals[interval_count / 2] * SIDOS_PIT_HZ;
}

unsigned long long
__sidos_uptime_us (void)
{
  if (tsc_hz == 0)
    {
      tsc_base = rdtsc ();
      tsc_hz = calibrate ();
    }

  unsigned __int128 elapsed = rdtsc () - tsc_base;
  return (unsigned long long) (elapsed * 1000000ULL / tsc_hz);
}
