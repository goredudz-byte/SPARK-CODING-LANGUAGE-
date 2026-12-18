#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
cat >"$t/expected" <<'END'
beam 3 70 5000000015
copy 55
pointer 42
wrap 0 -1 18446744073709551615
END
cat >"$t/more.sp" <<'END'
struct A
    n: i16
struct Pair
    a: A
    b: u32
fn pair(x: i16) -> Pair
    return Pair {a: A {n: x}, b: u32(-1)}
fn div(a: i64, b: i64) -> i64
    return a/b
fn main()
    mut p = pair(i16(11))
    p.a.n *= i16(3)
    let q = addr(p)
    q[0].b -= u32(1)
    print q.a.n, p.b, div(i64(-50),i64(3)), u64(-1)/u64(2), i8(-7)%i8(3)
END
for opt in -O0 -Os -O3; do
    ./sgcc --audit "$opt" types.sp -o "$t/demo"
    "$t/demo" >"$t/actual"
    diff -u "$t/expected" "$t/actual"
    ./sgcc "$opt" "$t/more.sp" -o "$t/more"
    "$t/more" >"$t/out"
    grep -Fxq '33 4294967294 -16 9223372036854775807 -1' "$t/out"
done
reject(){
    printf 'struct A\n    x: int\nfn main()\n%b\n' "$1" > "$t/bad.sp"
    if ./sgcc check "$t/bad.sp" >"$t/error" 2>&1; then exit 1; fi
    grep -Fq "$2" "$t/error"
}
reject '    let a = A {x: 3}\n    a.x = 2' 'needs mut'
reject '    let a = A {y: 3}' 'Unknown field'
reject '    let a = A {}' 'initializer'
reject '    let n = 1\n    let p = addr(n)' 'needs mut'
reject '    mut n = 1\n    let p: ptr_u8 = addr(n)' 'Type mismatch'
reject '    print u16(1)+i16(3)' 'Type mismatch'
echo 'PASS fixed widths, nested structs, typed pointers and diagnostics'
