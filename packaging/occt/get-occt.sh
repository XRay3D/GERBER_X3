#!/bin/bash
# Open CASCADE для модуля STEP: готовая из служебного выпуска, а если её там нет,
# собранная на месте. get-occt.sh <система> <каталог установки>
#
# Сборка идёт до получаса и меняется только вместе с make-occt.sh, поэтому
# лежит в предварительном выпуске occt-<версия>, как Qt для macOS. Новую туда
# кладёт keep-occt.sh, сразу после сборки; прежние остаются для старых веток.
#
# <система> -- часть имени файла: linux-x64, windows-x64, macos-arm64.
set -euo pipefail
[[ $# -eq 2 ]] || { echo "использование: $0 <система> <каталог установки>" >&2; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
. "$here/occt-file.sh" "$1"

mkdir -p "$2"
if curl -fsSL --retry 3 -o occt.tar.gz "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/$file"; then
  tar -xzf occt.tar.gz -C "$2"
  rm occt.tar.gz
  echo "Open CASCADE: готовая, $file"
else
  rm -f occt.tar.gz
  "$here/make-occt.sh" "$2"
fi
