/*
 * freertos_simpletrace - demo of trace.h.
 *
 * Shows:
 *   - scope style: TRACE_SCOPE(), nested, closed on every exit path
 *   - manual style: trace_begin()/trace_end(), one call per exit path
 *   - pause/resume: two disjoint spans recorded as a single sample
 *   - subtraction: loop - work to expose the blocked part
 *
 * Printing happens with every window closed: a dump costs milliseconds and
 * would pollute the sample.
 */

#include <stdio.h>
#include "CMSDK_CM3.h"      /* IRQn_Type, SystemCoreClock */
#include "FreeRTOS.h"
#include "task.h"
#include "trace.h"

void NVIC_Init(void)
{
    size_t i;

    for (i = 0; i < 32; i++) {
        NVIC_SetPriority((IRQn_Type)i, configMAX_SYSCALL_INTERRUPT_PRIORITY + 1);
    }
}

void setup(void)
{
    extern int stdout_init(void);

    stdout_init();
    NVIC_Init();
    trace_init();           /* no-op for the SysTick source */
}

/* Keeps the burn loop from being optimised away */
static volatile uint32_t sink;

static void burn(uint32_t loops)
{
    uint32_t i;

    for (i = 0; i < loops; i++) {
        sink += i * 3u;
    }
}

/*
 * Manual style: several exits, each needs its own trace_end().
 * Miss one and the stats are silently short.
 */
static int pick(int n)
{
    trace_mark_t mark = trace_begin(SLOT_WORK);

    if (n < 0) {
        trace_end(&mark);
        return -1;
    }

    burn(4000);

    trace_end(&mark);
    return n * 2;
}

/* Derived value: loop is the whole round, work is a nested part of it. */
static void report_gap(void)
{
    uint32_t loop_us = trace_total_us(SLOT_LOOP);
    uint32_t work_us = trace_total_us(SLOT_WORK);
    uint32_t gap_us  = (loop_us > work_us) ? (loop_us - work_us) : 0;
    uint32_t n       = trace_count(SLOT_LOOP);

    if (n == 0) {
        return;
    }
    printf("[trace] worker gap n=%u total=%uus avg=%uus  <= loop - work\n",
           (unsigned)n, (unsigned)gap_us, (unsigned)(gap_us / n));
}

static void TaskWorker(void *arg)
{
    uint32_t round = 0;

    (void)arg;

    for (;;) {
        /* Whole round, including the blocking part below */
        {
            TRACE_SCOPE(SLOT_LOOP);

            /* Work only */
            {
                TRACE_SCOPE(SLOT_WORK);

                burn(20000);
                pick((int)(round % 7) - 3);     /* sometimes exits early */
            }

            /*
             * Two disjoint spans with a 20 ms wait between them.
             * The wait is paused out, so this stays one sample with count +1.
             */
            {
                TRACE_SCOPE_NAMED(split, SLOT_SPLIT);

                burn(8000);
                trace_pause(&split);
                vTaskDelay(pdMS_TO_TICKS(20));
                trace_resume(&split);
                burn(8000);
            }

            vTaskDelay(pdMS_TO_TICKS(100));
        }

        /* Both windows are closed here; safe to print */
        if ((++round % 5) == 0) {
            report_gap();
            TRACE_DUMP("worker");
        }
    }
}

int main(void)
{
    setup();

#if (TRACE_CLOCK == 1)
    printf("simpletrace: SysTick + tick count @ %u Hz\n",
           (unsigned)SystemCoreClock);
#else
    printf("simpletrace: CMSDK TIMER0 free-running @ %u Hz\n",
           (unsigned)SystemCoreClock);
#endif

    xTaskCreate(TaskWorker,
                "worker",
                configMINIMAL_STACK_SIZE + 3 * 1024,
                NULL,
                tskIDLE_PRIORITY + 1,
                NULL);

    vTaskStartScheduler();

    for (;;) {
    }
}
