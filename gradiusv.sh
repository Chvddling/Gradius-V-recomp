#!/usr/bin/env bash
# Gradius V on Linux: ./gradiusv.sh "Gradius V (USA).iso" builds it the first time and starts it; later ./gradiusv.sh starts it.
# ./gradiusv.sh --build "Gradius V (USA).iso" builds it again (after an update).
set -euo pipefail
cd "$(dirname "$0")"
game=games/gradiusv
run=build/native-gradiusv/ps2run
again=0
if [ "${1:-}" = --build ]; then again=1; shift; fi
if [ "$again" = 1 ] || [ ! -x "$run" ]; then
  image="${1:-$game/disc.iso}"
  if [ ! -e "$image" ]; then
    echo "usage: ./gradiusv.sh \"/path/to/Gradius V (USA).iso\"   (your own disc image, SLUS-20712)" >&2; exit 2
  fi
  bash scripts/port.sh gradiusv "$image" --native-only
fi
exec "$run" "$game/disc/SLUS_207.12" --disc "$game/disc.iso" --window --game-dir "$game" --memcard "$game/gradiusv.ps2"
