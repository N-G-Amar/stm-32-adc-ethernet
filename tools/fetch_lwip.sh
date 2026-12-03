#!/usr/bin/env bash
# Gets lwIP 2.1.3 into third_party/lwip.
# Normally `git submodule update --init` does this. Use this script if the repo was
# uploaded through the GitHub web page (that drops the submodule link).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DST="$ROOT/third_party/lwip"
if [ -f "$DST/src/core/init.c" ]; then echo "lwIP already present"; exit 0; fi
if git -C "$ROOT" submodule status third_party/lwip >/dev/null 2>&1 && \
   git -C "$ROOT" submodule update --init third_party/lwip 2>/dev/null && [ -f "$DST/src/core/init.c" ]; then
    echo "lwIP fetched via submodule"; exit 0
fi
rm -rf "$DST"
git -c advice.detachedHead=false clone -q --depth 1 --branch STABLE-2_1_3_RELEASE \
    https://github.com/lwip-tcpip/lwip.git "$DST"
echo "lwIP STABLE-2_1_3_RELEASE cloned into third_party/lwip"
