#!/bin/sh
# K_2_K - stops Akai's MPC app, runs the K2000, brings MPC back when you hold MAIN.
SRC="${AZ0X_SCRIPT_SRCDIR:-$(pwd)}"
LOCK=/tmp/k-2-k.lock
[ -e "$LOCK" ] && exit 0
LOG="$SRC/launcher.log"
echo "launcher started $(date) on $(uname -m)" > "$LOG"
[ "$(uname -m)" = "aarch64" ] || { echo "this build is for the MPC One Gen 2 (64-bit) only" >> "$LOG"; exit 0; }
: > "$LOCK"
RUN=/tmp/k-2-k
back_to_mpc() {
  sync
  systemctl start acvs
  rm -f /tmp/k-2-k.lock
}
trap back_to_mpc EXIT INT TERM
# The first start: bring over (copy, not move) what was made in a test build, if its folder is still next to this one.
for OLD in "$SRC/../k-2-k" "$SRC/../K_2_K" "$SRC/../k2000-0.4"; do
  if [ ! -e "$SRC/memory.bin" ] && [ -e "$OLD/memory.bin" ]; then
    [ -e "$OLD/samples.bin" ] && cp "$OLD/samples.bin" "$SRC/samples.bin"
    [ ! -e "$SRC/Saves/K2000.img" ] && [ -e "$OLD/Saves/K2000.img" ] && cp "$OLD/Saves/K2000.img" "$SRC/Saves/K2000.img"
    [ -e "$OLD/tempo.txt" ] && cp "$OLD/tempo.txt" "$SRC/tempo.txt"
    cp "$OLD/memory.bin" "$SRC/memory.bin" && echo "brought over your sounds from $OLD" >> "$LOG"
  fi
done
# the card is mounted noexec, so the program runs from /tmp
mkdir -p "$RUN"
cp "$SRC/k-2-k" "$RUN/k-2-k" && chmod +x "$RUN/k-2-k" || { echo "copy failed" >> "$LOG"; exit 1; }
sync
systemctl stop acvs
sleep 2
K2_DIR="$SRC" "$RUN/k-2-k" >> "$LOG" 2>&1
echo "program exited with $? at $(date)" >> "$LOG"
