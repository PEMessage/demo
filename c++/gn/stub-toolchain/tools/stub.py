#!/usr/bin/env python3
"""Pseudo build tool: log the invocation, then create the requested output."""

import os
import sys


def main():
    args = sys.argv[1:]
    role = args[0] if args else "?"
    rest = args[1:]

    out = None
    if "-o" in rest:
        i = rest.index("-o")
        if i + 1 < len(rest):
            out = rest[i + 1]

    # Ninja runs in root_build_dir (out/), so the log lands in out/toolchain.log.
    with open("toolchain.log", "a") as f:
        f.write(f"[{role}] {' '.join(args)}\n")

    if out:
        os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
        with open(out, "w") as f:
            f.write(f"fake {role} output\n")


if __name__ == "__main__":
    main()
