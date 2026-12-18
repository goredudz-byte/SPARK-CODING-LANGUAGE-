#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
for prior in ../SGCC111 ../SGCC11 ../SGCC10 ../SGCC09 ../SGCC08 ../SGCC07; do
  if [[ ! -x sgcc-gcc && -x $prior/sgcc-gcc ]]; then
    install -m755 "$prior/sgcc-gcc" ./sgcc-gcc
  fi
done
exec make test
