#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ulimit -c 0
cat >"$tmp/raw.sp" <<'END'
fn main()
    let p = raw_alloc(1)
    rs!(p)
    print p[0]
END
./sgcc -O0 -c types.sp -o "$tmp/check.o"
nm -u "$tmp/check.o" > "$tmp/refs"
grep -q __stack_chk_fail "$tmp/refs"
grep -q __stack_chk_guard "$tmp/refs"
./sgcc -O0 types.sp -o "$tmp/guard"
"$tmp/guard" >"$tmp/ok"
./sgcc bounds.sp -o "$tmp/bounds"
./sgcc -O0 "$tmp/raw.sp" -o "$tmp/raw"
python3 - "$tmp" <<'PY'
import sys,subprocess,signal
quote=b"please sir! your machine is not this powerful or flexible! atleast give it realistic expectations!!\n"
for name,code in [('bounds',3),('raw',-signal.SIGSEGV)]:
 p=subprocess.run([sys.argv[1]+'/'+name],capture_output=True,timeout=5)
 if p.returncode!=code or p.stderr.count(quote)!=1 or p.stdout:
  raise SystemExit((name,p.returncode,p.stdout,p.stderr))
 print('PASS',name,code)
PY
