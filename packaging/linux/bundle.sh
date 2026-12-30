#!/bin/bash
# Собирает переносимый архив GGEasy для Linux.
# bundle.sh <каталог с GGEasy> <каталог окружения с Qt и библиотеками> <каталог архива>
#
# В архив попадает только то, чего на рабочем столе может не быть: Qt, ICU,
# GMP, среда GCC. Остальное берётся из системы пользователя, и это важно:
#  - glibc подменять нельзя, подмена ломает загрузку;
#  - OpenGL, libdrm, X11 и Wayland -- одно целое с видеодрайвером системы. Наша,
#    более старая копия не даёт ему загрузиться;
#  - fontconfig и xkbcommon помнят пути к своим файлам настроек, а в архиве
#    остались бы пути сборочной машины. FreeType идёт вместе с fontconfig:
#    системный fontconfig завтрашнего дня со старой нашей FreeType не загрузится.
set -euo pipefail
[[ $# -eq 3 ]] || { echo "использование: $0 <каталог GGEasy> <каталог окружения> <каталог архива>" >&2; exit 1; }
bin=$1 env=$(realpath "$2") out=$3
root=$(cd "$(dirname "$0")/../.." && pwd)
# Новее этой glibc в архиве ничего требовать не должно.
max_glibc=${MAX_GLIBC:-2.28}

from_system() {
  case "$1" in
    ld-linux*|libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libresolv.so*|libutil.so*) ;;
    libGL.so*|libEGL.so*|libGLX.so*|libOpenGL.so*|libGLdispatch.so*|libGLESv2.so*|libgbm.so*|libdrm.so*) ;;
    libX11.so*|libX11-xcb.so*|libxcb.so*|libXau.so*|libXdmcp.so*|libwayland-*|libxkbcommon*) ;;
    libfontconfig.so*|libfreetype.so*|libexpat.so*|libz.so*) ;;
    libglib-2.0.so*|libgobject-2.0.so*|libgio-2.0.so*|libgmodule-2.0.so*|libgthread-2.0.so*|libdbus-1.so*) ;;
    *) return 1 ;;
  esac
}
elves() { find "$out" -type f \( -name GGEasy -o -name '*.so*' \); }

mkdir -p "$out/lib" "$out/plugins" "$out/share/applications"
cp "$bin/GGEasy" "$bin/libggcore.so" "$out/"
cp -r "$bin/scripts" "$bin/translations" "$out/"
# Только *.so: рядом лежат ещё проверочные программы, им в архиве не место.
cp "$bin"/plugins/*.so "$out/plugins/"
cp -r "$root/LICENSE" "$root/LICENSES" "$root/THIRD-PARTY.md" "$root/examples" "$out/"

# Плагины Qt -- в тот же plugins/, что и плагины программы; дорогу к ним
# показывает qt.conf. Свои программа грузит по явному пути, подкаталоги Qt им
# не мешают. Значки программы -- SVG: без iconengines их не видно.
mkdir "$out/plugins/platforms"
cp "$env"/lib/qt6/plugins/platforms/libq{xcb,wayland,offscreen,minimal}*.so "$out/plugins/platforms/"
for dir in xcbglintegrations iconengines imageformats styles tls \
  wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
  [[ ! -d $env/lib/qt6/plugins/$dir ]] || cp -r "$env/lib/qt6/plugins/$dir" "$out/plugins/"
done
printf '[Paths]\nPlugins = plugins\nTranslations = translations\n' > "$out/qt.conf"

chmod -R u+w "$out"
# Qt связан с libOpenGL.so.0, а она стоит не на каждом рабочем столе. Те же
# функции отдаёт libGL.so.1, которая есть везде.
elves | xargs -n1 patchelf --replace-needed libOpenGL.so.0 libGL.so.1

# Зависимости -- по спискам самих файлов, пока не перестанут появляться новые.
while :; do
  before=$(find "$out/lib" -type f | wc -l)
  for lib in $(elves | xargs -n1 patchelf --print-needed | sort -u); do
    from_system "$lib" && continue
    [[ -e $out/$lib || -e $out/lib/$lib ]] && continue
    [[ -e $env/lib/$lib ]] || { echo "нет библиотеки $lib" >&2; exit 1; }
    cp -L "$env/lib/$lib" "$out/lib/"
    chmod u+w "$out/lib/$lib"
    patchelf --replace-needed libOpenGL.so.0 libGL.so.1 "$out/lib/$lib"
  done
  [[ $before != $(find "$out/lib" -type f | wc -l) ]] || break
done

# Каждый файл ищет соседей сам: путь поиска по цепочке не передаётся.
elves | while read -r file; do
  up=$(realpath --relative-to="$(dirname "$file")" "$out")
  patchelf --set-rpath "\$ORIGIN/$up:\$ORIGIN/$up/lib" "$file"
done

# Ярлык и значки в раскладке XDG; install-desktop.sh ставит их в меню.
cp "$root/packaging/linux/ggeasy.desktop" "$out/share/applications/"
cp -r "$root/packaging/linux/icons" "$out/share/"
cp "$root/packaging/linux/install-desktop.sh" "$out/"

for file in lib/libQt6Core.so.6 lib/libstdc++.so.6 lib/libgcc_s.so.1 plugins/platforms/libqxcb.so \
  plugins/iconengines/libqsvgicon.so plugins/libgcprofile.so plugins/libfile_step.so; do
  [[ -e $out/$file ]] || { echo "в архиве нет $file" >&2; exit 1; }
done
newest=$(elves | while read -r file; do readelf -VW "$file" | grep -oE 'GLIBC_2\.[0-9]+' | sort -u | sed "s|$|  $file|"; done | sort -V | tail -n 1)
echo "Самая новая glibc в архиве: $newest"
need=${newest%% *}
[[ $(printf '%s\n' "${need#GLIBC_}" "$max_glibc" | sort -V | tail -n 1) == "$max_glibc" ]] \
  || { echo "архив требует glibc новее $max_glibc" >&2; exit 1; }
echo "Файлов: $(find "$out" -type f | wc -l), размер: $(du -sh "$out" | cut -f1)"
