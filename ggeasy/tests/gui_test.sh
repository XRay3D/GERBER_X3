#!/bin/bash
# gui_test.sh <проверка> <GGEasy> <libggeasy_gui_test.so> <каталог вывода>
#
# Настройки, база инструментов и скрипты пользователя не участвуют.
#
# UPDATE=1 с проверкой scriptdocs записывает в справку указатели классов и функций.
set -eu
name=$1; exe=$2; lib=$3; rm -rf "$4"; mkdir -p "$4"; out=$(cd "$4" && pwd)
root=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$out"/{cfg/XrSoft,data,run}; chmod 700 "$out/run"
printf '[MainWindow]\nlocale=en\n' > "$out/cfg/XrSoft/GGEasy.conf"
# Настройки прежних версий: options проверяет, что выбранное в них не потерялось.
[ "$name" = options ] && printf '[GCode]\ncbxDrillRetract=1\ncbxProfileSort=1\n' >> "$out/cfg/XrSoft/GGEasy.conf"
gg() {
    env -u DISPLAY -u WAYLAND_DISPLAY QT_QPA_PLATFORM=offscreen HOME="$out" XDG_CONFIG_HOME="$out/cfg" XDG_DATA_HOME="$out/data" \
        XDG_CACHE_HOME="$out/data" XDG_RUNTIME_DIR="$out/run" GUI_TEST="$name" GUI_TEST_OUT="$out" GUI_TEST_ROOT="$root" "$@"
}
board=$root/plugins/gcode/tests/board
cat > "$out/script.txt" <<END
tools file="$board/tools.json"
open "$board/copper.gbr" "$board/outline.gbr" "$board/panel.dxf"
set copper=0.035 board=1.5 home=-5,-5 zero=0,0
select outline.gbr
profile tool="mill 1" depth=board side=outside name=one
select panel.dxf
profile tool="mill 1" depth=1 side=on name=two
$([ "$name" = options ] && echo "open \"$root/ggeasy/tests/circles.dxf\"")
save-project "$out/test.g2g"
END
gg "$exe" --batch --script "$out/script.txt" > "$out/prepare.txt" 2>&1 || { cat "$out/prepare.txt"; exit 1; }
gg LD_PRELOAD="$lib" timeout 100 "$exe" "$out/test.g2g" > "$out/log.txt" 2>&1 || { grep '^GUI' "$out/log.txt" || tail -30 "$out/log.txt"; exit 1; }
grep '^GUI' "$out/log.txt"
grep -q '^GUI: done' "$out/log.txt"
