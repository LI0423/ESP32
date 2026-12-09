#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$(mktemp "${TMPDIR:-/tmp}/companion_timer_test.XXXXXX")"
PET_BIN="$(mktemp "${TMPDIR:-/tmp}/companion_pet_test.XXXXXX")"
FEED_BIN="$(mktemp "${TMPDIR:-/tmp}/companion_feed_sprite_test.XXXXXX")"
BEHAVIOR_BIN="$(mktemp "${TMPDIR:-/tmp}/companion_behavior_test.XXXXXX")"
DIRECTOR_BIN="$(mktemp "${TMPDIR:-/tmp}/companion_director_test.XXXXXX")"
trap 'rm -f "$BIN" "$PET_BIN" "$FEED_BIN" "$BEHAVIOR_BIN" "$DIRECTOR_BIN"' EXIT
# Product wall clock is CST-8; host tests must use the same POSIX TZ.
export TZ=CST-8
python3 "$ROOT/tools/gen_deskpal_sprites.py" --check
cc -std=c17 -Wall -Wextra -Werror -I"$ROOT/main" \
   "$ROOT/tools/test_companion_timer.c" \
   "$ROOT/main/companion_timer.c" \
   "$ROOT/main/companion_schedule.c" \
   "$ROOT/main/companion_serial.c" \
   "$ROOT/main/companion_progress.c" \
   "$ROOT/assets/deskpal/deskpal_sprites.c" \
   -o "$BIN"
cc -std=c17 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -I"$ROOT/main" \
   "$ROOT/tools/test_companion_pet.c" \
   "$ROOT/main/companion_pet.c" \
   "$ROOT/main/companion_schedule.c" \
   -o "$PET_BIN"
cc -std=c17 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L \
   -I"$ROOT/main" -I"$ROOT/tools/host_stubs" \
   "$ROOT/tools/test_companion_feed_sprite.c" \
   "$ROOT/main/companion_ui.c" \
   "$ROOT/main/companion_behavior.c" \
   "$ROOT/main/companion_director.c" \
   "$ROOT/main/companion_pet.c" \
   "$ROOT/main/companion_schedule.c" \
   "$ROOT/main/companion_progress.c" \
   "$ROOT/assets/deskpal/deskpal_sprites.c" \
   "$ROOT/tools/host_stubs/lcd_stub.c" \
   -o "$FEED_BIN"
cc -std=c17 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -I"$ROOT/main" \
   "$ROOT/tools/test_companion_behavior.c" \
   "$ROOT/main/companion_behavior.c" \
   "$ROOT/main/companion_director.c" \
   "$ROOT/main/companion_pet.c" \
   "$ROOT/main/companion_schedule.c" \
   -o "$BEHAVIOR_BIN"
cc -std=c17 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -I"$ROOT/main" \
   "$ROOT/tools/test_companion_director.c" \
   "$ROOT/main/companion_director.c" \
   "$ROOT/main/companion_pet.c" \
   "$ROOT/main/companion_schedule.c" \
   -o "$DIRECTOR_BIN"
"$BIN"
"$PET_BIN"
"$FEED_BIN"
"$BEHAVIOR_BIN"
"$DIRECTOR_BIN"
# 30-day cadence report for the window-event director (informational).
cc -std=c17 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -I"$ROOT/main" \
   "$ROOT/tools/director_sim.c" \
   "$ROOT/main/companion_director.c" \
   "$ROOT/main/companion_pet.c" \
   "$ROOT/main/companion_schedule.c" \
   -o "$ROOT/build/director_sim" 2>/dev/null \
   && "$ROOT/build/director_sim" 30 2>/dev/null | grep -E "days,|phase days" \
   || echo "director sim skipped"
python3 "$ROOT/tools/test_deskpal_pak_index.py"
