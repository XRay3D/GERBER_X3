#!/bin/bash
# Кладёт собранную Open CASCADE в служебный выпуск, если её там ещё нет.
# keep-occt.sh <система> <каталог установки>; нужны gh и GH_TOKEN.
set -euo pipefail
[[ $# -eq 2 ]] || { echo "использование: $0 <система> <каталог установки>" >&2; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
. "$here/occt-file.sh" "$1"

assets() { gh release view "$tag" --json assets --jq '.assets[].name'; }
! assets 2>/dev/null | grep -xF "$file" || exit 0
tar -czf "$file" -C "$2" .
# Задания трёх систем идут разом: выпуск мог создать соседнее.
gh release view "$tag" >/dev/null 2>&1 || gh release create "$tag" --prerelease --latest=false \
  --target master --title "Open CASCADE для сборки модуля STEP (служебное)" \
  --notes "Служебные файлы: Open CASCADE $version, собранная packaging/occt/make-occt.sh, чтобы не собирать её заново для каждого выпуска. Это не GGEasy, программа -- в выпусках с номером версии." \
  || gh release view "$tag" >/dev/null
gh release upload "$tag" "$file" --clobber
rm "$file"
# Прежние сборки для этой системы больше никому не нужны.
assets | { grep "^occt-$version-$1-" || true; } | while read -r old; do
  [[ $old == "$file" ]] || gh release delete-asset "$tag" "$old" --yes
done
