/*
 * trace.h - minimal elapsed-time instrumentation.
 *
 * One job: accumulate how long code spans take, print once at a chosen point.
 *
 * Rules that keep the numbers meaningful:
 *   - hot path is "read counter + a few adds": no printf, no division
 *   - never print inside a window; dump only when every window is closed
 *     (dump clears the counters)
 *   - slot stats are non-atomic: one context per slot, or add a critical section
 *   - 32-bit counter with unsigned subtraction: one window < 2^32 ticks
 *     (~171 s at 25 MHz)
 *
 * Three call styles:
 *   TRACE_SCOPE(slot)                              auto-close on any exit
 *   trace_begin(slot) / trace_end(&m)              manual, split lifecycles
 *   TRACE_SCOPE_NAMED(m, slot) + trace_pause/resume  gaps excluded, one sample
 */
#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>
#include "CMSDK_CM3.h"      /* SysTick / CMSDK_TIMER0 / SystemCoreClock */

/* Master switch. -DTRACE_EN=0 turns every call into a no-op. */
#ifndef TRACE_EN
#define TRACE_EN 1
#endif

/*
 * Clock source:
 *   1 = FreeRTOS SysTick + xTaskGetTickCount() (default, uses no peripheral)
 *   0 = CMSDK TIMER0, free-running 32-bit
 *
 * SysTick is not free-running: it reloads every tick (LOAD+1 = 25000 at 1 kHz),
 * so now = tick * (LOAD + 1) + (LOAD - VAL), re-reading the tick to catch a
 * reload between the two reads. That costs ~25-35 cycles vs ~3 for TIMER0 and
 * keeps a one-tick uncertainty window if the tick ISR is late. It also needs
 * the scheduler running, breaks under tickless idle, and is not ISR-safe.
 *
 * On real silicon use DWT->CYCCNT (1 cycle, free-running, no stitching);
 * QEMU does not model it, so the demo needs one of the two sources above.
 */
#ifndef TRACE_CLOCK
#define TRACE_CLOCK 1
#endif

#if (TRACE_EN == 1) && (TRACE_CLOCK == 1)
#include "FreeRTOS.h"
#include "task.h"
#endif

/*
 * Slot list: add one X(suffix, label) line. It expands to the SLOT_* enum and
 * to the label table in trace.c, so SLOT_COUNT can never disagree with them.
 */
#define TRACE_SLOTS(X)              \
    X(LOOP,  "loop")                \
    X(WORK,  "work")                \
    X(SPLIT, "split")

#define TRACE_SLOT_ENUM(name, text) SLOT_##name,
enum {
    TRACE_SLOTS(TRACE_SLOT_ENUM)
    SLOT_COUNT
};
#undef TRACE_SLOT_ENUM

typedef struct {
    uint32_t count;     /* completed samples */
    uint32_t total;     /* ticks */
    uint32_t max;       /* longest sample, ticks */
    uint32_t min;       /* shortest sample, ticks */
} trace_slot_t;

/* One measurement. Scope style: local with cleanup. Manual: you own it. */
typedef struct {
    int slot;
    uint32_t start;     /* start of the open segment */
    uint32_t elapsed;   /* ticks from closed segments */
    uint8_t paused;
} trace_mark_t;

#if TRACE_EN

/* Init the clock source. Call once from main(). */
void trace_init(void);

/* Current count, monotonic, wraps at 2^32. */
#if (TRACE_CLOCK == 1)

static inline uint32_t trace_now(void)
{
    uint32_t t1, t2, val, load;

    /* equal tick reads: VAL belongs to the same tick period */
    do {
        t1  = (uint32_t)xTaskGetTickCount();
        val = SysTick->VAL;
        t2  = (uint32_t)xTaskGetTickCount();
    } while (t1 != t2);

    load = SysTick->LOAD;
    return t1 * (load + 1u) + (load - val);
}

#else /* TRACE_CLOCK == 0 */

/* Down-counter read as an increasing now. TIMER0 is free here: the RTOS tick
 * uses SysTick and run-time stats are disabled. */
static inline uint32_t trace_now(void)
{
    return 0xFFFFFFFFu - CMSDK_TIMER0->VALUE;
}

#endif /* TRACE_CLOCK */

static inline trace_mark_t trace_begin(int slot)
{
    trace_mark_t mark;

    mark.slot    = slot;
    mark.start   = trace_now();
    mark.elapsed = 0;
    mark.paused  = 0;
    return mark;
}

/* Also the cleanup handler of TRACE_SCOPE. Records exactly one sample. */
void trace_end(trace_mark_t *mark);

/*
 * Pause/resume, for spans with excluded gaps:
 *
 *   TRACE_SCOPE_NAMED(m, SLOT_X);
 *   ...                 included
 *   trace_pause(&m);    excluded
 *   trace_resume(&m);
 *   }                   one sample, count +1
 *
 * Repeated pause/resume calls are ignored. Pause and resume must run in the
 * same context as the mark.
 */
void trace_pause(trace_mark_t *mark);
void trace_resume(trace_mark_t *mark);

/* Print every non-empty slot, then clear. */
void trace_dump(const char *tag);

/* Clear without printing. */
void trace_clear(void);

/* Per-slot totals for derived values such as outer - inner. */
uint32_t trace_total_us(int slot);
uint32_t trace_count(int slot);

/*
 * Scope style: one line at the top of a block, closed on every exit path.
 * The generated name carries the line number, so nesting and siblings work.
 */
#define TRACE_SCOPE_NAMED(name, slot)                           \
    trace_mark_t name                                           \
        __attribute__((cleanup(trace_end), unused)) =           \
            trace_begin(slot)

#define TRACE_SCOPE_AT(slot, line)                              \
    TRACE_SCOPE_NAMED(trace_mark_##line, slot)

#define TRACE_SCOPE(slot)       TRACE_SCOPE_AT(slot, __LINE__)

#define TRACE_DUMP(tag)         trace_dump(tag)

#else /* !TRACE_EN */

#define TRACE_SCOPE(slot)       do { } while (0)
#define TRACE_DUMP(tag)         do { } while (0)

/* Keep the name so trace_pause(&m) still compiles when tracing is off. */
#define TRACE_SCOPE_NAMED(name, slot)                           \
    trace_mark_t name __attribute__((unused))

static inline void trace_init(void) { }
static inline void trace_clear(void) { }
static inline void trace_end(trace_mark_t *mark) { (void)mark; }
static inline void trace_pause(trace_mark_t *mark) { (void)mark; }
static inline void trace_resume(trace_mark_t *mark) { (void)mark; }
static inline uint32_t trace_now(void) { return 0; }
static inline uint32_t trace_total_us(int slot) { (void)slot; return 0; }
static inline uint32_t trace_count(int slot) { (void)slot; return 0; }

static inline trace_mark_t trace_begin(int slot)
{
    trace_mark_t mark = { slot, 0, 0, 0 };
    return mark;
}

#endif /* TRACE_EN */

#endif /* TRACE_H */
