#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for opt in -O0 -Os -O3; do
    ./sgcc "$opt" --audit systems.sp -o "$d/demo"
    "$d/demo" >"$d/out"
    diff -u - "$d/out" <<'END'
grown 6 7 0
copy 42 99
shrink 1 99
empty 0
rotate 84
END
done
./sgcc -S systems.sp -o "$d/demo.s"
grep -F 'xorl %eax, %eax' "$d/demo.s"
grep -F '.byte 0x90,0x90' "$d/demo.s"
grep -F 'roll $1,' "$d/demo.s"
reject(){
    printf 'fn main()\n%b\n' "$1" > "$d/bad.sp"
    if ./sgcc "$d/bad.sp" -o "$d/bad" >"$d/msg" 2>&1; then exit 1; fi
    grep -Fq "$2" "$d/msg"
}
reject '    spasm\n        hex "9z"' 'hexadecimal'
reject '    let x = alloc(1)\n    resize(x, 5)' 'mutable owned'
reject '    let x = raw_alloc(1)\n    resize(x, 5)' 'mutable owned'
reject '    print asm_i32("nop", 2)' 'input/output'
cat >"$d/stress.sp" <<'END'
fn main()
    mut a = [42]
    for i in 0..1000
        resize(a, 2+i%11)
        let b = clone(a)
        a = resized(b, 1)
    print a[0]
END
./sgcc --audit "$d/stress.sp" -o "$d/test"
"$d/test" >"$d/out"
grep -qx 42 "$d/out"
echo 'PASS systems'
