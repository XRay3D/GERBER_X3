#!/bin/bash
# Все виды УП во всех вариантах для grbl и grblHAL: сверху, снизу, раскладкой и
# с перекосом осей. Ни одна не должна вести фрезу сквозь материал.
#
#   check_variants.sh каталог-сборки каталог-вывода [ключи variants.py]
#
# QUICK=1 -- каждый четырнадцатый вариант: для ctest, секунды вместо минуты.
# Настройки и база инструментов пользователя не участвуют.
set -u
here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$1" && pwd); mkdir -p "$2"; out=$(cd "$2" && pwd); shift 2
parts=${PARTS:-8}
last=$parts
[ -n "${QUICK:-}" ] && parts=43 && last=3

settings() { # имя перекос
    mkdir -p "$out/$1/cfg/XrSoft" "$out/$1/run"; chmod 700 "$out/$1/run"
    printf '[MainWindow]\nlocale=en\n[GCode]\n%b' "$2" > "$out/$1/cfg/XrSoft/GGEasy.conf"
}

run() { # имя часть ключ-проверки ключи-сценария
    local name=$1 part=$2 check=$3 dir=$out/$1/$2; shift 3
    mkdir -p "$dir/home"
    python3 "$here/variants.py" "$dir" --part=$part/$parts "$@" > "$dir/script.txt"
    env -u DISPLAY -u WAYLAND_DISPLAY HOME="$dir/home" XDG_CONFIG_HOME="$out/$name/cfg" XDG_DATA_HOME="$dir/home" \
        XDG_CACHE_HOME="$dir/home" XDG_RUNTIME_DIR="$out/$name/run" \
        "$bin/GGEasy" --batch --script "$dir/script.txt" > "$dir/log.txt" 2>&1 \
        || { echo "$name/$part: $(grep '^GGEasy:' "$dir/log.txt")"; return 1; }
    local bad=0
    for post in grbl grblhal grblhal-options; do
        [ -d "$dir/$post" ] || continue
        "$bin/plugins/gcode_check" --quiet $check "$dir/all.g2g" "$dir/$post" > "$dir/$post.txt" || { echo "$name/$part $post:"; cat "$dir/$post.txt"; bad=1; }
    done
    return $bad
}

# Прямоугольник 100 x 80 на станке с осями под 89.5° вышел с такими диагоналями.
skew=
for tool in Mill Laser; do
    skew+="dsbxSkew${tool}Width=100\ndsbxSkew${tool}Height=80\ndsbxSkew${tool}Diagonal1=128.606\ndsbxSkew${tool}Diagonal2=127.516\n"
done
settings top ''; settings bottom ''; settings tiles ''; settings skew "$skew"
failed=0; pids=()
for ((part = 1; part <= last; ++part)); do
    run top $part '' "$@" & pids+=($!)
    run bottom $part '' --bottom "$@" & pids+=($!)
    run tiles $part '' --tiles "$@" & pids+=($!)
    run skew $part --skew=0.5 "$@" & pids+=($!)
done
for pid in "${pids[@]}"; do wait "$pid" || failed=1; done
cat "$out"/*/*/grbl*.txt | grep -h '^УП' | awk '{u += $2; m += $4} END {print "УП " u ", движений " m}'
[ $failed = 0 ] && echo "замечаний нет"
exit $failed
