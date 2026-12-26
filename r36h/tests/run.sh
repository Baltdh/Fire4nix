#!/bin/bash
# Opens the packaged browser through the real Ports launcher, with a virtual
# R36H gamepad and a 640x480 Wayland compositor. usage: run.sh ZIP OUTPUT_DIR
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mkdir -p "$2" && cd "$2" && pwd)"
card="$(mktemp -d)"
unzip -q "$1" -d "$card"
ports="$card/roms/ports"
export XDG_RUNTIME_DIR="$card/run" WAYLAND_DISPLAY=wayland-1 FIRE4NIX_PROFILE="$card/profile"
mkdir -m700 "$XDG_RUNTIME_DIR"
printf 'output HEADLESS-1 resolution 640x480\ndefault_border none\n' >"$card/sway.conf"
WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 sway -c "$card/sway.conf" >"$out/sway.log" 2>&1 &
sway=$!
python3 -m http.server 8099 --bind 127.0.0.1 --directory "$here/site" >"$out/http.log" 2>&1 &
http=$!
mkfifo "$card/steps"
python3 "$here/pad.py" uinput "$out" hold <"$card/steps" >"$out/steps.log" 2>&1 &
exec 9>"$card/steps"
trap 'kill $sway $http 2>/dev/null || true; exec 9>&-' EXIT
sleep 3

steps() { printf '%s\n' "$@" >&9; }
finish() { # wait for the browser, then check how it ended
  local code=0
  timeout 60 tail --pid="$1" -f /dev/null || { cat "$ports/fire4nix/ultimo-log.txt"; echo "FAIL: did not close"; exit 1; }
  wait "$1" || code=$?
  cp "$ports/fire4nix/ultimo-log.txt" "$out/log-$2.txt"
  cat "$out/log-$2.txt"
  [ "$code" = 0 ] || { echo "FAIL: exit code $code"; exit 1; }
}
check() { grep -q -- "$1" "$2" && echo "ok: $1" || { echo "FAIL: $1"; exit 1; }; }

start=$(date +%s%N)
bash "$ports/Fire4Nix.sh" >/dev/null &
browser=$!
for _ in $(seq 300); do grep -q first_page_loaded "$ports/fire4nix/ultimo-log.txt" 2>/dev/null && break; sleep .1; done
echo "first page after $((($(date +%s%N) - start) / 1000000)) ms"
sleep 2
ps -eo user:12,rss,args | grep -E 'usr/bin/fire4nix|WebKit(Web|Network)Process' | grep -v grep | tee "$out/processes.txt"
steps shot:inicio down down shot:foco start wait:0.5 type:r36h.br shot:teclado b select+start
finish "$browser" inicio
check 'gamepads=1' "$out/log-inicio.txt"
check 'web_sandbox=on' "$out/log-inicio.txt"
check 'first_page_loaded=yes' "$out/log-inicio.txt"
check 'closed_normally=yes' "$out/log-inicio.txt"
if grep -E '^root.*(usr/bin/fire4nix|WebKit(Web|Network)Process)' "$out/processes.txt"; then
  echo "FAIL: running as root"; exit 1
fi

# A page over HTTP: link, typing, checkbox, list, button and pointer. The page
# reports what it received, and the server log is the evidence.
bash "$ports/Fire4Nix.sh" http://127.0.0.1:8099/ >/dev/null &
browser=$!
sleep 6
steps down a wait:0.5 down a wait:1 type:oi shot:digitando b wait:0.5 down a wait:0.5 down a wait:0.5 shot:lista down a wait:0.5 \
      down a wait:1 stick:0,-1800,1.5 stick:-1800,0,1.5 shot:ponteiro a wait:1 shot:formulario select+start
finish "$browser" pagina
for event in link text=oi check=true list=dois button corner; do check "event?$event " "$out/http.log"; done

# The exit hotkey kills the launcher with SIGKILL: nothing may be left behind.
bash "$ports/Fire4Nix.sh" >/dev/null &
sleep 5
pkill -KILL -f "^/tmp/fire4nix-run" || true
sleep 1
if pgrep -a WebKit; then echo "FAIL: processes left behind"; exit 1; fi
if losetup -a | grep fire4nix; then echo "FAIL: loop device left behind"; exit 1; fi
echo "R36H package test: PASS"
