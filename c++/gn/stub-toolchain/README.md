# stub-toolchain

Minimal GN sample where the whole toolchain is fake: `cc` / `cxx` / `alink` /
`link` / `stamp` / `copy` all call `tools/stub.py`, which logs the arguments to
`out/toolchain.log` and creates the `-o` output file. Nothing is really
compiled; use the log to see how `source_set`, `static_library`, `executable`,
and `config` turn into toolchain calls.

## Usage

```sh
gn gen out
ninja -C out
cat out/toolchain.log
```

## What to look for

- `source_set("math")` has no `alink` call; its `.o` goes straight into `app`'s
  `link` line.
- `static_library("greet")` compiles `.o` then runs `alink` to make `.a`, which
  `app`'s `link` consumes.
- `public_configs` turns `include_dirs` into `-I../lib/math` for dependents.
- `config("warnings")` adds `-DGN_DEMO=1 -Wall` to each target's compile call.
