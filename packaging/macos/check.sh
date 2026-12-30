#!/bin/bash
# Проверяет готовый образ на чистой системе: всё ли нашлось, открывается ли
# окно, считается ли УП.
# check.sh <образ.dmg> <каталог для снимка окна и УП>
set -euo pipefail
dmg=$1 out=$2
mkdir -p "$out"
out=$(cd "$out" && pwd)
echo "== macOS $(sw_vers -productVersion), $(uname -m)"

mount=$(mktemp -d)
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mount" "$dmg"
ls -l "$mount"
cp -R "$mount/GGEasy.app" "$out/"
cp -R "$mount/examples/plate" "$out/"
hdiutil detach -quiet "$mount" || true
app=$out/GGEasy.app
exe=$app/Contents/MacOS/GGEasy
codesign --verify --deep --strict "$app"

# Только системные библиотеки и свои: на раннере стоит Homebrew, и забытая
# ссылка на него здесь сработала бы, а у пользователя -- нет.
bad=$(find "$app" -type f \( -name '*.dylib' -o -name GGEasy \) -exec otool -L {} \; \
  | grep -vE '^/.*:$|^.*\.app/.*:$' | awk '{print $1}' | grep -vE '^(@rpath/|/usr/lib/|/System/)' | sort -u || true)
[[ -z $bad ]] || { echo "лишние ссылки:"; echo "$bad"; exit 1; }

"$exe" --version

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
DYLD_PRINT_LIBRARIES=1 "$exe" "$out/square.gbr" -c "select all" \
  -c "tools file=$out/tools.json" -c "profile tool=mill side=outside depth=0.1" -c "save-gcode dir=$out/gcode post=grbl" > "$out/log.txt" 2>&1 &
pid=$!
for _ in $(seq 60); do
  sleep 1
  compgen -G "$out/gcode/*" >/dev/null && break
  kill -0 $pid 2>/dev/null || { echo "программа закрылась сама"; grep -v 'dyld\[' "$out/log.txt" | tail -n 60; exit 1; }
done
screencapture -x "$out/window.png" || true
kill $pid 2>/dev/null || true
wait $pid 2>/dev/null || true
grep -v 'dyld\[' "$out/log.txt" | head -n 40 || true
! grep 'dyld\[' "$out/log.txt" | grep -E '/opt/|/usr/local/|/Users/' | grep -vF "$app" || { echo "загружено чужое"; exit 1; }
[[ $(grep -c 'PlugIns/lib' "$out/log.txt") -ge 10 ]] || { echo "плагины не загрузились"; exit 1; }
grep -hE '^G0?1|X' "$out"/gcode/* | head -n 5 || { echo "УП нет"; exit 1; }
ls "$HOME/Library/Application Support/XrSoft/GGEasy/scripts/posts"
# Пример целиком, без окна: модель STEP, все обработки, запись УП.
(cd "$out/plate" && "$exe" --batch --script plate.txt) > "$out/plate.log" 2>&1 || { tail -n 40 "$out/plate.log"; exit 1; }
[[ $(find "$out/plate/gcode" -type f | wc -l) -eq 16 ]] || { echo "пример: УП не все"; tail -n 40 "$out/plate.log"; exit 1; }
rm -rf "$app"
echo "== программа работает"
