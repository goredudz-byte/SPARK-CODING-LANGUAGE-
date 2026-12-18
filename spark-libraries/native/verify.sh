#!/usr/bin/env bash
# Test an already built toolchain. Trap attempts to compile C or C++.
set -euo pipefail
cd "$(dirname "$0")"
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
export COMPILER_PATH="$t${COMPILER_PATH:+:$COMPILER_PATH}" SGCC_MARK="$t/hit"
cat >"$t/cc1" <<'TRAP'
#!/bin/sh
echo "$0" >> "$SGCC_MARK"
exit 99
TRAP
chmod +x "$t/cc1"
cp "$t/cc1" "$t/cc1plus"
if gcc -x c -c /dev/null -o "$t/probe.o" 2>/dev/null || [[ ! -s $SGCC_MARK ]]; then
    echo 'C compiler trap control failed' >&2
    exit 1
fi
rm "$SGCC_MARK"
for src in hello demo memory drive systems types; do
    ./sgcc -v -c "$src.sp" -o "$t/$src.o" 2>"$t/trace"
    grep -E '/sparks1 .*--object' "$t/trace"
    LC_ALL=C readelf -h "$t/$src.o" >"$t/header"
    grep -q 'Type:.*REL ' "$t/header"
    ./sgcc --headless "$src.sp" -o "$t/$src"
    SP_SNAPSHOT="$t/frame.ppm" SP_FRAMES=1 "$t/$src" >"$t/$src.txt"
done
test -s "$t/frame.ppm"
grep -Fx 'sum 276' "$t/demo.txt"
grep -Fx "rotate 84" "$t/systems.txt"
grep -Fx "beam 3 70 5000000015" "$t/types.txt"
test ! -e "$SGCC_MARK"
echo 'PASS native object output with GCC C and C++ frontends blocked'
