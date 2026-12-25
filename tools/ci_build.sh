#!/bin/bash
# GrimoireVNA: build the firmware and the modules with CI's compiler (Ubuntu 24.04's gcc 13.2), in
# Docker, and check the budgets. GPL v3 or later.
# A newer gcc makes the firmware up to 3 KB smaller: what fits here may not fit there (2026-12-25).
# Run it before a push. It builds a copy: firmware/build stays as it is.
#   tools/ci_build.sh
set -e
cd "$(dirname "$0")/.."
IMG=grimoire-ci:ubuntu24.04
docker image inspect $IMG > /dev/null 2>&1 || docker build -t $IMG - <<'D'
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends gcc-arm-none-eabi libnewlib-arm-none-eabi make python3 git && rm -rf /var/lib/apt/lists/*
D
tar -c --exclude=.git --exclude='build*' --exclude=out --exclude=third_party/renode . \
  | docker run --rm -i $IMG bash -c '
      mkdir /src && cd /src && tar -x --no-same-owner
      make -C firmware -j"$(nproc)" VERSION="\"GrimoireVNA ci\"" > /tmp/log 2>&1 || { grep -E "error|overflow|will not fit|calibration" /tmp/log; exit 1; }
      make -C firmware size-check 2> /dev/null | grep -E "part|RAM|OVER"
      make -C modules 2>&1 | grep -E "GVM:|rror"'
