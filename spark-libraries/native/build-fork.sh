#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD
jobs=${JOBS:-2}
bash build.sh
mkdir -p .work
cd .work
if [[ ! -f gcc-14.2.0/gcc/gcc.cc ]]; then
  sum=44e6872715a380fe08418ea42b58d3c90de7d5dfd9f525bbf4dacba415c2266a
  if [[ ! -f gcc.deb ]]; then
    curl -fL --retry 3 https://deb.debian.org/debian/pool/main/g/gcc-14/gcc-14-source_14.2.0-19_all.deb -o gcc.part
    mv gcc.part gcc.deb
  fi
  echo "$sum  gcc.deb" | sha256sum -c -
  dpkg-deb -x gcc.deb unpack
  tar -xJf unpack/usr/src/gcc-14/gcc-14.2.0-dfsg.tar.xz
fi
src=$PWD/gcc-14.2.0
if ! grep -q '"@sparks"' "$src/gcc/gcc.cc"; then
  patch -d "$src" -p1 < "$root/gcc.patch"
fi
mkdir -p build
cd build
if [[ ! -f Makefile ]]; then
 "$src/configure" --disable-bootstrap --disable-multilib --disable-werror --enable-languages=c \
  --without-isl --disable-nls --disable-libsanitizer --disable-libquadmath --disable-libgomp \
  --disable-libssp --disable-libatomic --disable-libitm --disable-libstdcxx \
  --prefix="$root/.work/private" CFLAGS='-O0 -g0' CXXFLAGS='-O0 -g0'
fi
make -j"$jobs" configure-gcc all-libiberty all-libcpp all-libdecnumber all-build-libiberty all-build-libcpp all-libbacktrace
make -j"$jobs" -C gcc xgcc
install -m755 gcc/xgcc "$root/sgcc-gcc"
cd "$root"
bash test.sh
bash verify.sh
