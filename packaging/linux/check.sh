#!/bin/bash
# Проверяет готовый архив на чистой системе: всё ли нашлось, открывается ли
# окно, считается ли УП.
# check.sh <распакованный архив> [<каталог для снимка окна и УП>]
set -euo pipefail
app=$(realpath "$1")
out=$(realpath -m "${2:-$(mktemp -d)}")
mkdir -p "$out"
export HOME=$out/home XDG_RUNTIME_DIR=$out/run
mkdir -p "$HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
. /etc/os-release
echo "== $PRETTY_NAME, $(ldd --version | head -n 1)"

missing=$(for file in "$app/GGEasy" "$app/libggcore.so" "$app"/plugins/*.so "$app"/plugins/{platforms/libqxcb,iconengines/libqsvgicon}.so; do
  ldd "$file" 2>&1 | grep -E 'not found' | sed "s|^|$(basename "$file"): |"
done || true)
[[ -z $missing ]] || { echo "$missing" | sort -u; exit 1; }

# Без отложенной привязки: недостающая функция видна сразу, а не при вызове.
export LD_BIND_NOW=1
QT_QPA_PLATFORM=offscreen "$app/GGEasy" --version

cat > "$out/square.gbr" <<'G'
%TF.FileFunction,Copper,L1,Top*%
%FSLAX46Y46*%
%MOMM*%
%LPD*%
G36*
X0Y0D02*
G01*
X10000000Y0D01*
X10000000Y5000000D01*
X0Y5000000D01*
X0Y0D01*
G37*
M02*
G
# База инструментов на чистой системе пуста.
echo '{"tools": [{"id": 1, "type": 1, "name": "mill", "diameter": 1, "stepover": 0.5, "passDepth": 1,
  "feedRate": 600, "plungeRate": 120, "spindleSpeed": 12000}]}' > "$out/tools.json"
# Окно -- настоящее, на виртуальном экране: так проверяются и xcb, и OpenGL
# системы рядом с нашими библиотеками. После сценария оно остаётся.
Xvfb :77 -screen 0 1280x800x24 >/dev/null 2>&1 &
trap 'kill %1 2>/dev/null || true' EXIT
sleep 2
export DISPLAY=:77
QT_QPA_PLATFORM=xcb timeout 60 "$app/GGEasy" "$out/square.gbr" -c "select all" \
  -c "tools file=$out/tools.json" -c "profile tool=mill side=outside depth=0.1" -c "save-gcode dir=$out/gcode post=grbl" > "$out/log.txt" 2>&1 &
pid=$!
for _ in $(seq 50); do
  sleep 1
  compgen -G "$out/gcode/*" >/dev/null && break
  kill -0 $pid 2>/dev/null || { echo "программа закрылась сама"; tail -n 40 "$out/log.txt"; exit 1; }
done
! command -v import >/dev/null || import -window root "$out/window.png" || true
kill $pid 2>/dev/null || true
wait $pid 2>/dev/null || true
grep -hE '^G0?1|X' "$out"/gcode/* | head -n 5 || { echo "УП нет"; tail -n 40 "$out/log.txt"; exit 1; }
# Пример целиком, без окна: модель STEP, все обработки, запись УП.
cp -r "$app/examples/plate" "$out/plate"
(cd "$out/plate" && timeout 300 "$app/GGEasy" --batch --script plate.txt) > "$out/plate.log" 2>&1 || { tail -n 40 "$out/plate.log"; exit 1; }
[[ $(find "$out/plate/gcode" -type f | wc -l) -eq 16 ]] || { echo "пример: УП не все"; tail -n 40 "$out/plate.log"; exit 1; }
echo "== архив работает"
