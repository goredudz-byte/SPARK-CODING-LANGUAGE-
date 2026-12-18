#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tool=$PWD/sgcc
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp *.sp "$tmp"
cd "$tmp"
"$tool" --version
for f in hello demo flow; do
 "$tool" check "$f.sp"
 "$tool" run "$f.sp" >native.log
 if readelf -l "$f" | grep INTERP; then exit 1; fi
done
grep -Fx 'ok 6' native.log
printf 'Sparks native\nsum 276\nfib 55\nlogic true\nmath -3 -2 0\n' >expected
for op in -O0 -Os -Oz -O2 -O3; do
 "$tool" run "$op" demo.sp >actual
 cmp expected actual
done
"$tool" --ir -O2 demo.sp
grep 'rt_int' demo.ir | head
cp demo.sp 'two words.sp'
"$tool" -S 'two words.sp'
test -s 'two words.s'
"$tool" -v -c demo.sp 2>trace
grep '/sparks1 ' trace
if grep -E '/cc1(plus)? ' trace; then exit 1; fi
printf 'fn main()\n    let x = 1\n    x = 2\n' >invalid.sp
echo preserved >invalid
if "$tool" invalid.sp 2>error;then exit 1;fi
grep -q 'Assignment needs mut' error
grep -qx preserved invalid
printf 'fn main()\n    print 1/0\n' >zero.sp
"$tool" zero.sp
rc=0
./zero || rc=$?
test "$rc" = 2

"$tool" --audit run memory.sp >actual
printf 'sum 65\nreplaced 45\nafter release 0\nmanual 42\n' >expected
cmp actual expected
"$tool" --audit stress.sp
(ulimit -v 8192; ./stress) >actual
grep -Fx 10000 actual
"$tool" run intentional.sp
rc=0
"$tool" --audit run intentional.sp 2>trace || rc=$?
test "$rc" = 6
grep 'SGCC audit' trace
printf 'fn main()\n    let a = [1]\n    print a[-1]\n' >bounds.sp
rc=0
"$tool" run bounds.sp || rc=$?
test "$rc" = 3
printf 'fn main()\n    mut a = alloc(0)\n    rs!(a)\n    rs!(a)\n    a = [4]\n    a[0] *= 2\n    print a[0],len("Sparks")\n' >again.sp
"$tool" --audit run again.sp >actual
grep -Fx '8 6' actual
echo "PASS core"
"$tool" --headless drive.sp -o snapshot
SP_FRAMES=1 SP_SNAPSHOT=first.ppm ./snapshot
SP_FRAMES=60 SP_SNAPSHOT=last.ppm ./snapshot
if cmp -s first.ppm last.ppm; then exit 1; fi
python3 - <<'PY'
p=open("last.ppm","rb").read()
header=b"P6\n320 180\n255\n"
assert p.startswith(header) and len(p)==len(header)+320*180*3
def pixel(x,y):
    i=len(header)+(y*320+x)*3
    return tuple(p[i:i+3])
assert pixel(0,0)==(32,19,80)
assert pixel(155,130)==(249,70,65)
assert pixel(227,65)==(255,196,101)
PY
"$tool" drive.sp
readelf -d drive >dynamic
grep libX11 dynamic
"$tool" run hello.sp | grep -Fx 'Hello from Sparks!'
echo 'PASS graphics and console'
