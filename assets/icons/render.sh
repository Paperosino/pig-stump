#!/bin/sh
set -eu
cd "$(dirname "$0")"
for size in 16 22 24 32 48 64 96 128 256 512 1024; do
    rsvg-convert -w "$size" -h "$size" -o "$size.png" pig-stump.svg
done
