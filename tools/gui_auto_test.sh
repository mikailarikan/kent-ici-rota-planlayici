#!/bin/bash
# ============================================================================
# GUI otomatik etkileşim testi (Xvfb + xdotool)
# Gerçek fare/klavye olayları gönderir, ekran görüntüsü alır.
# Kullanım: bash tools/gui_auto_test.sh [çıktı_dizini]
# ============================================================================
set -eu
OUT="${1:-build/gui_tests}"
mkdir -p "$OUT"
DISPLAY_NUM=99
export DISPLAY=":$DISPLAY_NUM"

Xvfb ":$DISPLAY_NUM" -screen 0 1280x800x24 >/dev/null 2>&1 &
XPID=$!
sleep 1.5

cleanup() { [ -z "${APID:-}" ] || kill "$APID" 2>/dev/null || true; kill "$XPID" 2>/dev/null || true; wait "$XPID" 2>/dev/null || true; }
trap cleanup EXIT

shot() { import -window root "$OUT/$1.png" 2>/dev/null; echo "  → $OUT/$1.png"; }

# Uygulamayı başlat (demo rota yüklü, düzenleme modu kapalı)
./build/rotaist-gui >/dev/null 2>&1 &
APID=$!
sleep 3
WID=$(xdotool search --onlyvisible --name "Rota" 2>/dev/null | tail -1)
[ -z "${WID:-}" ] && WID=$(xdotool search --onlyvisible --class "rotaist" 2>/dev/null | tail -1)
if [ -z "${WID:-}" ]; then echo "PENCERE BULUNAMADI"; exit 1; fi
xdotool windowfocus --sync "$WID"
sleep 0.5

echo "== T1: NEREDEN alanına yazma + autocomplete =="
xdotool mousemove 1060 84 mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.4      # NEREDEN input
xdotool key --clearmodifiers --delay 120 ctrl+a
xdotool type --delay 60 "kadikoy"                  # Türkçesiz yazım
sleep 0.8; shot "t1_typing_kadikoy"

echo "== T2: Mesajlaşma — Esc popup'ı kapatır, metin korunur =="
xdotool key Escape; sleep 0.5; shot "t2_escape_popup_closed"

echo "== T3: Yeniden yaz + ↓↓ + Enter (klavyeyle seçim) =="
xdotool key --clearmodifiers --delay 120 ctrl+a
xdotool type --delay 60 "havalimani"
sleep 0.8; shot "t3_ambiguous_list"
xdotool key --delay 150 Down; sleep 0.3; shot "t3b_highlight_second"
xdotool key --delay 120 Return; sleep 0.6; shot "t4_enter_pick"

echo "== T5: ⇄ yer değiştirme =="
xdotool mousemove 970 140; sleep 0.3; xdotool mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.6; shot "t5_swap"

echo "== T6: Haritada durağa sol tık → seçim kartı =="
xdotool mousemove 600 557; sleep 0.4; xdotool mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.7; shot "t6_map_click_card"

echo "== T7: Kartta 'Başlangıç yap' =="
xdotool mousemove 650 642; sleep 0.3; xdotool mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.8; shot "t7_card_set_origin"

echo "== T8: Haritayı sürükle (pan) — yanlış seçim olmamalı =="
xdotool mousemove 400 600 mousedown 1
for x in 420 450 480 510 540; do xdotool mousemove $x 600; sleep 0.05; done
xdotool mouseup 1; sleep 0.6; shot "t8_after_pan"

echo "== T9: Ctrl+Z arama alanındayken editörü tetiklememeli =="
xdotool mousemove 1060 200 mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.3
xdotool key --clearmodifiers --delay 120 ctrl+a; xdotool type --delay 60 "lev"
sleep 0.5
xdotool key --clearmodifiers --delay 120 ctrl+z; sleep 0.6; shot "t9_ctrlz_in_field"

echo "== T10: Türkçe karakter yapıştırma (pano) =="
xdotool mousemove 1060 200 mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.3
xdotool key --clearmodifiers --delay 120 ctrl+a
printf 'Şişli' | xclip -selection clipboard 2>/dev/null || true
xdotool key --clearmodifiers --delay 120 ctrl+v; sleep 0.8; shot "t10_paste_turkish"

echo "== T11: Pencereyi daralt (800x600) — taşma kontrolü =="
xdotool windowsize "$WID" 800 600; sleep 1.2; shot "t11_narrow_window"

echo "== T12: Rota Bul =="
xdotool windowsize "$WID" 1280 800; sleep 1.0
# Önce Şişli sorgusunun ilk önerisini fareyle seç; sonra rotayı hesapla.
xdotool mousemove 1030 236; sleep 0.4; xdotool mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 0.7
shot "t12_mouse_pick"
xdotool mousemove 1060 532; sleep 0.3; xdotool mousedown 1; sleep 0.12; xdotool mouseup 1; sleep 1.0; shot "t12_route"

kill $APID 2>/dev/null
echo "TAMAM — yalnızca görüntüler üretildi; başarı için manuel inceleme gerekir: $OUT"
