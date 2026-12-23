#!/usr/bin/env bash
# Usage: nix develop -c ./run.sh
set -u

cd "$(dirname "$0")"
flags="-mcpu=cortex-m3 -mthumb -Os -mslow-flash-data -fstack-protector"

for major in 10 11 12 13 14 15; do
    var="GCC_$major"
    gcc="${!var:?please run inside nix develop}"
    ver=$("$gcc" -dumpfullversion)

    if log=$("$gcc" $flags -c main.c -o /dev/null 2>&1); then
        echo "gcc-$major ($ver): OK"
    else
        echo "gcc-$major ($ver): ICE/ERROR"
        echo "$log"
    fi
done
