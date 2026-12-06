#!/bin/sh
# Invoke under xvfb-run from project root. Requires xdotool and ImageMagick.
# Captures must be visually inspected; assertions are in CTest.
set -eu
mkdir -p docs/faz3
./build/rotaist-gui --real --offline > /tmp/rotaist-real-gui.log 2>&1 & pid=$!
sleep 1
id=$(xdotool search --name 'Rota' | head -1)
[ -n "$id" ]
xdotool windowfocus --sync "$id"
import -window "$id" docs/faz3/manual-0.png
xdotool mousemove --window "$id" 950 81 click 1 type --clearmodifiers --delay 80 'Esenler'
sleep 0.4
import -window "$id" docs/faz3/manual-1.png
xdotool mousemove --window "$id" 960 105 click 1
sleep 0.4
import -window "$id" docs/faz3/manual-2.png
xdotool mousemove --window "$id" 950 149 click 1 type --clearmodifiers --delay 80 'Goztepe'
sleep 0.4
import -window "$id" docs/faz3/manual-3.png
xdotool mousemove --window "$id" 960 171 click 1
sleep 0.4
xdotool mousemove --window "$id" 1050 228 click 1
sleep 0.6
import -window "$id" docs/faz3/manual-4-route.png
xdotool mousemove --window "$id" 1050 298 click 1
sleep 0.4
import -window "$id" docs/faz3/manual-5-alternative.png
xdotool mousemove --window "$id" 240 650 click 1
sleep 0.5
import -window "$id" docs/faz3/manual-6-leg.png
xdotool mousemove --window "$id" 1050 263 click 1
sleep 0.5
import -window "$id" docs/faz3/manual-7-fit.png
kill "$pid"; wait "$pid" || true
