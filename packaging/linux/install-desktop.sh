#!/bin/sh
# Ярлык GGEasy в меню приложений и значок -- для текущего пользователя.
# Запускать из распакованного архива: ./install-desktop.sh
# Убрать: ./install-desktop.sh --remove
set -eu
here=$(cd "$(dirname "$0")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}
apps=$data/applications
icons=$data/icons/hicolor

if [ "${1:-}" = "--remove" ]; then
  rm -f "$apps/ggeasy.desktop"
  find "$icons" -path '*/apps/ggeasy.png' -delete 2>/dev/null || true
  echo "Ярлык GGEasy убран."
  exit 0
fi

[ -x "$here/GGEasy" ] || { echo "GGEasy не найден рядом со скриптом: $here" >&2; exit 1; }
mkdir -p "$apps"
for dir in "$here"/share/icons/hicolor/*/apps; do
  size=$(basename "$(dirname "$dir")")
  mkdir -p "$icons/$size/apps"
  cp "$dir/ggeasy.png" "$icons/$size/apps/ggeasy.png"
done
# Exec -- полный путь: архив лежит где угодно, PATH его не знает.
sed "s|^Exec=.*|Exec=\"$here/GGEasy\" %f|" "$here/share/applications/ggeasy.desktop" > "$apps/ggeasy.desktop"
command -v update-desktop-database >/dev/null && update-desktop-database "$apps" 2>/dev/null || true
command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q "$icons" 2>/dev/null || true
echo "Ярлык GGEasy добавлен в меню приложений."
