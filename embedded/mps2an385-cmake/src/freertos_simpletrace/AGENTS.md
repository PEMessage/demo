# AGENTS.md — freertos_simpletrace

## What this is

Minimal elapsed-time instrumentation for task code: accumulate per-site
`count / total / min / max`, print once at a chosen point. Two call styles:

- scope: `TRACE_SCOPE(slot)` — closes itself on block exit (covers every
  `return` / `goto`), via `__attribute__((cleanup))`.
- manual: `trace_mark_t m = trace_begin(slot); ... trace_end(&m);` — for
  multiple exit paths or when the end point lives elsewhere.
- non-contiguous: `TRACE_SCOPE_NAMED(m, slot)` + `trace_pause(&m)` /
  `trace_resume(&m)` — excluded spans are not counted, and the whole thing is
  still **one** sample (`count` +1). Repeated pause/resume pairs are fine;
  duplicate pause or resume is ignored. A mark left paused at scope exit still
  records its accumulated time.

## Rules that keep the numbers meaningful

1. **No printing inside a measurement window.** `trace_dump()` does all the
   printing; call it when no window is open (it clears the counters).
2. Hot path is "read counter + a few adds". Division and `%u` formatting stay
   in `trace_dump()`.
3. Unsigned subtraction handles wrap; a single window must be shorter than
   2^32 ticks (~171 s at 25 MHz).
4. `trace_total_us(slot)` exists so the app can subtract slots itself
   (outer − inner) instead of paying for a second measurement layer.
5. Resolution is 1 µs; `min=0us` means "shorter than 1 µs", not "no sample".
6. Pause/resume accumulates into `mark->elapsed`; `trace_end()` adds the open
   segment only when `!paused`, then calls `slot_add()` once. Only `slot_add()`
   touches `count`, which is why paused segments never inflate it.
7. A mark is not thread-safe: pause/resume/end must run in the same context.

## Clock source (`TRACE_CLOCK`)

| Value | Source | Cost of `trace_now()` | Caveats |
|-------|--------|----------------------|---------|
| `1` (default) | FreeRTOS SysTick + `xTaskGetTickCount()` | ~2 calls + 2 loads + MLA ≈ 25–35 cycles | needs scheduler running; breaks with tickless idle; not ISR-safe; 1-tick uncertainty window |
| `0` | CMSDK TIMER0, free-running 32-bit | 2 instructions (`ldr` + `mvn`) ≈ 3 cycles | borrows a peripheral |

SysTick is 24-bit and reloads every tick, so it is **not** free-running:
`now = tick * (LOAD + 1) + (LOAD - VAL)`, re-reading the tick to detect a
reload landing between the two reads. On real silicon prefer `DWT->CYCCNT`
(single cycle, no peripheral, no stitching); QEMU does not model it.

Switch: `cmake -B out/freertos_simpletrace -DTRACE_CLOCK=0`.

## Notes

- `-DTRACE_EN=0` turns every call into a no-op; both paths must keep compiling.
- Slots come from one X-macro list `TRACE_SLOTS(X)` in `trace.h`; it expands to
  the `SLOT_*` enum and to `slot_name[]` in `trace.c`. Add one `X(NAME, "label")`
  line; `SLOT_COUNT` follows automatically.

## Build / Run

```bash
make src/freertos_simpletrace
make src/freertos_simpletrace run
```
