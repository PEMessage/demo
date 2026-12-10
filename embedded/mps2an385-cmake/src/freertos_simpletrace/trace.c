/*
 * trace.c - implementation of trace.h.
 *
 * Assumptions behind the numbers:
 *   - nothing prints while a window is open
 *   - the hot path only reads the counter and adds
 *   - the counter runs in the same clock domain as the measured code
 */

#include <stdio.h>
#include "CMSDK_CM3.h"      /* SystemCoreClock, CMSDK_TIMER0 */
#include "trace.h"

#if TRACE_EN

static trace_slot_t slots[SLOT_COUNT];

#define TRACE_SLOT_NAME(name, text) [SLOT_##name] = text,
static const char *const slot_name[SLOT_COUNT] = {
    TRACE_SLOTS(TRACE_SLOT_NAME)
};
#undef TRACE_SLOT_NAME

void trace_init(void)
{
#if (TRACE_CLOCK == 0)
    /* 32-bit free-running: reload at zero, so `now` is just an up-counter */
    CMSDK_TIMER0->CTRL   = 0;
    CMSDK_TIMER0->RELOAD = 0xFFFFFFFFu;
    CMSDK_TIMER0->VALUE  = 0xFFFFFFFFu;
    CMSDK_TIMER0->CTRL   = CMSDK_TIMER_CTRL_EN_Msk;
#else
    /* SysTick is started and maintained by FreeRTOS; nothing to do. */
#endif
}

/*
 * Ticks to microseconds. Timer and CPU share the clock (25 MHz on MPS2), so
 * us = ticks / ticks_per_us. Cortex-M3 has UDIV, so this is one instruction.
 */
static uint32_t ticks_to_us(uint32_t ticks)
{
    uint32_t ticks_per_us = SystemCoreClock / 1000000UL;

    if (ticks_per_us == 0) {
        return ticks;
    }
    return ticks / ticks_per_us;
}

/* Record one completed sample. The only place that touches count/total/min/max. */
static void slot_add(int slot, uint32_t ticks)
{
    trace_slot_t *p;

    if ((slot < 0) || (slot >= SLOT_COUNT)) {
        return;
    }

    p = &slots[slot];

    /* first sample seeds min/max, so 0 cannot be confused with "no sample" */
    if (p->count == 0) {
        p->count = 1;
        p->total = ticks;
        p->max   = ticks;
        p->min   = ticks;
        return;
    }

    p->count++;
    p->total += ticks;
    if (ticks > p->max) {
        p->max = ticks;
    }
    if (ticks < p->min) {
        p->min = ticks;
    }
}

void trace_end(trace_mark_t *mark)
{
    uint32_t total;

    if (mark == NULL) {
        return;
    }

    total = mark->elapsed;
    if (!mark->paused) {
        total += trace_now() - mark->start;     /* unsigned: wrap-safe */
    }

    slot_add(mark->slot, total);
}

void trace_pause(trace_mark_t *mark)
{
    if ((mark == NULL) || mark->paused) {
        return;
    }

    mark->elapsed += trace_now() - mark->start;
    mark->paused = 1;
}

void trace_resume(trace_mark_t *mark)
{
    if ((mark == NULL) || !mark->paused) {
        return;
    }

    mark->start = trace_now();
    mark->paused = 0;
}

uint32_t trace_total_us(int slot)
{
    if ((slot < 0) || (slot >= SLOT_COUNT)) {
        return 0;
    }
    return ticks_to_us(slots[slot].total);
}

uint32_t trace_count(int slot)
{
    if ((slot < 0) || (slot >= SLOT_COUNT)) {
        return 0;
    }
    return slots[slot].count;
}

void trace_clear(void)
{
    int i;

    for (i = 0; i < SLOT_COUNT; i++) {
        slots[i].count = 0;
        slots[i].total = 0;
        slots[i].max   = 0;
        slots[i].min   = 0;
    }
}

/*
 * Print and clear. Output is microseconds with 1 us resolution (25 ticks at
 * 25 MHz), so a sample shorter than that shows as 0us.
 */
void trace_dump(const char *tag)
{
    int i;

    for (i = 0; i < SLOT_COUNT; i++) {
        const trace_slot_t *p = &slots[i];
        const char *name = slot_name[i] ? slot_name[i] : "?";
        uint32_t total_us;
        uint32_t avg_us;

        if (p->count == 0) {
            continue;
        }

        total_us = ticks_to_us(p->total);
        avg_us   = total_us / p->count;

        printf("[trace] %s %s n=%u total=%uus avg=%uus min=%uus max=%uus\n",
               tag, name,
               (unsigned)p->count,
               (unsigned)total_us,
               (unsigned)avg_us,
               (unsigned)ticks_to_us(p->min),
               (unsigned)ticks_to_us(p->max));
    }

    trace_clear();
}

#endif /* TRACE_EN */
