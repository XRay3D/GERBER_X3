#!/usr/bin/env bash
# Снимки для справки модулей: GGEasy без экрана (offscreen), двойная
# плотность (QT_SCALE_FACTOR=2): 1 логический пиксель = 2 пикселя PNG.
#
#   ggeasy/doc/tools/make-screenshots.sh <каталог сборки> <каталог платы>
#
# Каталог платы -- Gerber X3 с компонентами и сверловкой (пример LibrePCB
# can2usb из gerber-job-format-x3-librepcb-sample-1_en). Отдельными запусками:
# SHOT_X3 -- каталог платы с цепями и компонентами (пример Ucamco
# gerber-layer-format-x3-stickhub_en), SHOT_DXF (плоский чертёж со слоями) и
# SHOT_DXF3D (с 3D-сетью). Модель STEP -- из тестов её модуля. База инструментов и параметры форм -- из SHOT_TOOLS (по
# умолчанию рабочие ~/.local/share/XrSoft/GGEasy), настройки -- чистые, во
# временном каталоге: рабочие настройки и списки последних файлов не меняются.
#
# Снимок кладётся в <модуль>/doc/<язык>/images/ того модуля, где на него ссылается
# страница (images/<имя>.png) или стоит метка <!-- снимок: <имя>.png -- ... -->;
# метка заменяется ссылкой на снимок.
#
#   SHOT_LANG=ru|en     язык интерфейса и справки (по умолчанию ru); у базы
#                       инструментов из SHOT_TOOLS имена должны быть на нём же;
#   SHOT_ONLY=имя,имя   снять только эти;
#   SHOT_PHASES='x y'   только эти запуски: board, lines, x3, dxf, step, editor;
#   SHOT_RAW=<каталог>  копия всех снимков как есть;
#   SHOT_DRY=1          не раскладывать по справке;
#   SHOT_QPA=xcb        на настоящем экране с OpenGL: без него нет 3D-вида, а с
#                       ним и gcode-viewer (editor);
#   SHOT_THEME=0|1|2    тема: системная (по умолчанию; без экрана -- светлая),
#                       светлая, тёмная.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
[[ $# -ge 2 ]] || { echo "использование: $0 <каталог сборки> <каталог платы>" >&2; exit 1; }
build=$(realpath "$1")
board=$(realpath "$2")
lang=${SHOT_LANG:-ru}
tools=${SHOT_TOOLS:-$HOME/.local/share/XrSoft/GGEasy}

# Вместе с модулями: собранные с прежними заголовками роняют программу.
cmake --build "$build" --target all ggeasy_shooter -j16 >/dev/null
shooter=$(find "$build/ggeasy" -name libggeasy_shooter.so | head -n 1)
# Сборок в bin несколько; только что собранная -- самая новая.
exe=${GGEASY_EXE:-$(find "$root/bin" "$build" -name GGEasy -type f -perm -u+x -printf '%T@ %p\n' 2>/dev/null | sort -rn | head -n 1 | cut -d' ' -f2-)}
[[ -x $exe ]] || { echo "не найден GGEasy (GGEASY_EXE)" >&2; exit 1; }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/cfg/XrSoft" "$tmp/data/XrSoft/GGEasy" "$tmp/out" "$tmp/board"
printf '[MainWindow]\nlocale=%s\n\n[Viewer]\ncbxTheme=%s\n' "$lang" "${SHOT_THEME:-0}" > "$tmp/cfg/XrSoft/GGEasy.conf"
cp "$tools"/*.json "$tmp/data/XrSoft/GGEasy/" 2>/dev/null || true
cp "$board"/* "$tmp/board/"
files=()
for pattern in '*COPPER-TOP*' '*COPPER-BOTTOM*' '*OUTLINES*' '*DRILLS-PTH*' '*PnP-TOP*'; do
  files+=("$(find "$tmp/board" -name "$pattern" | head -n 1)")
done
# Окно «Новая версия» -- по выдуманному выпуску из файла, без сети.
printf '{"tag_name": "v9.9.9", "html_url": "https://github.com/XRay3D/GERBER_X3/releases"}\n' > "$tmp/release.json"

# Запуск программы со снимками: фаза сценария (см. shooter.cpp) и её файлы.
shoot() {
  local phase=$1
  shift
  [[ -z ${SHOT_PHASES:-} || " $SHOT_PHASES " == *" $phase "* ]] || return 0
  (cd "$tmp" &&
    XDG_CONFIG_HOME="$tmp/cfg" XDG_DATA_HOME="$tmp/data" SHOT_OUT="$tmp/out" SHOT_DATA="$tmp/board" \
    SHOT_LANG="$lang" SHOT_PHASE="$phase" SHOT_ONLY="${SHOT_ONLY:-}" GGEASY_UPDATE_URL="file://$tmp/release.json" \
    QT_SCALE_FACTOR=2 QT_QPA_PLATFORM="${SHOT_QPA:-offscreen:configfile=$here/screen.json}" LD_PRELOAD="$shooter" \
    timeout 900 "$exe" "$@" 2>&1 | grep '^SHOT' || true)
}
shoot board "${files[@]}"
# Две открытые линии -- для меток хода в профиле.
python3 - "$tmp/lines.dxf" <<'EOF'
import sys
out = [0, 'SECTION', 2, 'ENTITIES']
for line in ([(5, 5), (5, 9), (8, 9, -0.5), (10, 9), (10, 5)], [(13, 5), (13, 9), (18, 9)]):
    out += [0, 'LWPOLYLINE', 8, '0', 90, len(line), 70, 0]
    for x, y, *bulge in line:
        out += [10, x, 20, y] + ([42, bulge[0]] if bulge else [])
out += [0, 'ENDSEC', 0, 'EOF']
open(sys.argv[1], 'w').write('\n'.join(map(str, out)) + '\n')
EOF
shoot lines "$tmp/lines.dxf"
if [[ -n ${SHOT_X3:-} ]]; then
  x3=()
  for pattern in '*F_Cu*' '*Edge_Cuts*' '*pnp_top*'; do
    x3+=("$(find "$(realpath "$SHOT_X3")" -name "$pattern" | head -n 1)")
  done
  shoot x3 "${x3[@]}"
else
  echo "SHOT_X3 не задан: снимки компонентов и цепей Gerber пропущены"
fi
if [[ -n ${SHOT_DXF:-} && -n ${SHOT_DXF3D:-} ]]; then
  shoot dxf "$(realpath "$SHOT_DXF")" "$(realpath "$SHOT_DXF3D")"
else
  echo "SHOT_DXF и SHOT_DXF3D не заданы: снимки DXF пропущены"
fi
shoot step "$root/plugins/file/step/tests/enclosure.step"
# Просмотр УП и редактор скриптов -- на готовом проекте.
sample=$root/plugins/gcode/tests/board
cat > "$tmp/editor.txt" <<EOF
tools file="$sample/tools.json"
open "$sample/copper.gbr" "$sample/outline.gbr"
set copper=0.035 board=1.5 home=-5,-5 zero=0,0
select outline.gbr
profile tool="mill 1" depth=board side=outside name=outline
save-project "$tmp/editor.g2g"
EOF
if [[ -z ${SHOT_PHASES:-} || " $SHOT_PHASES " == *" editor "* ]]; then
  XDG_CONFIG_HOME="$tmp/cfg" XDG_DATA_HOME="$tmp/data" QT_QPA_PLATFORM=offscreen "$exe" --batch --script "$tmp/editor.txt"
  shoot editor "$tmp/editor.g2g"
fi

if [[ -n ${SHOT_RAW:-} ]]; then
  mkdir -p "$SHOT_RAW"
  cp "$tmp/out"/*.png "$SHOT_RAW/" 2>/dev/null || true
fi
[[ -n ${SHOT_DRY:-} ]] && { echo "SHOT_DRY: в справку не разложены"; exit 0; }

python3 - "$root" "$tmp/out" "$lang" <<'EOF'
import pathlib, re, shutil, sys
root, out, lang = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3]
pages = [p for p in root.glob(f'**/doc/{lang}/*.md') if '/bin/' not in str(p) and 'third_party' not in str(p)]
placeholder = re.compile(r'<!-- снимок: ([\w.-]+\.png) — (.*?) -->')
def caption(text):
    text = re.split(r'[:,;(]| — ', text)[0].strip()
    return text[:1].upper() + text[1:]
placed = set()
for page in pages:
    text = page.read_text(encoding='utf-8')
    names = {m.group(1) for m in placeholder.finditer(text)} | set(re.findall(r'images/([\w.-]+\.png)', text))
    changed = False
    for name in names:
        shot = out / name
        if not shot.exists():
            continue
        images = page.parent / 'images'
        images.mkdir(exist_ok=True)
        shutil.copy(shot, images / name)
        placed.add(name)
        text, n = placeholder.subn(lambda m: f'![{caption(m.group(2))}](images/{name})' if m.group(1) == name else m.group(0), text)
        changed |= n > 0
    if changed:
        page.write_text(text, encoding='utf-8')
for shot in sorted(out.glob('*.png')):
    if shot.name not in placed:
        print('лишний снимок (нет места в справке):', shot.name)
for page in pages:
    for m in placeholder.finditer(page.read_text(encoding='utf-8')):
        print('нет снимка:', m.group(1), '--', page.relative_to(root))
EOF
echo "Снимки разложены по doc/$lang/images модулей."
