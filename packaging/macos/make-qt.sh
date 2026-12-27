#!/bin/bash
# Собирает Qt для macOS на стандартной библиотеке GCC.
# make-qt.sh <каталог установки>
#
# Программе нужен GCC 16 (рефлексия C++26), а он живёт со своей libstdc++.
# Готовый Qt -- и с qt.io, и из Homebrew -- собран на libc++. Смешивать их
# нельзя: QMap держит внутри std::map, а устроен он в двух библиотеках
# по-разному, и QVariantMap, полученный от такого Qt, портил бы память молча.
#
# Сам GCC Qt не соберёт: части для macOS написаны на Objective-C++ с блоками.
# Поэтому компилятор -- clang из Xcode, а заголовки и библиотека -- от GCC.
#
# Сборка продолжается с места остановки: готовый модуль отмечен в
# <каталог установки>/.built и второй раз не собирается, а внутри модуля
# скомпилированные файлы берутся из ccache, если он есть. WORK задаёт каталог
# сборки; чтобы ccache узнавал файлы, он должен быть одним и тем же.
set -euo pipefail
[[ $# -eq 1 ]] || { echo "использование: $0 <каталог установки>" >&2; exit 1; }
version=6.11.3
prefix=$1
gcc=$(brew --prefix gcc)/bin/g++-16
# Настоящий путь: временный каталог macOS -- за символической ссылкой, а Qt в
# таком собираться отказывается.
work=${WORK:-$(mktemp -d)}
mkdir -p "$work" "$prefix/.built"
work=$(cd "$work" && pwd -P)

# Каталоги заголовков C++ -- у самого GCC, чтобы не гадать об их именах.
includes=()
while read -r dir; do
  includes+=(-isystem "$(cd "$dir" && pwd)")
done < <("$gcc" -E -x c++ -v /dev/null 2>&1 | sed -n '/#include <...>/,/End of search/p' | grep '/c++/')
# Через opt, а не Cellar: в пути Cellar версия GCC, и с её сменой готовый Qt
# потерял бы библиотеку.
lib=$(brew --prefix gcc)/lib/gcc/current
[[ -e $lib/libstdc++.dylib ]] || { echo "нет $lib/libstdc++.dylib" >&2; exit 1; }
echo "GCC: $("$gcc" -dumpfullversion), заголовки: ${includes[*]}, библиотека: $lib"

cxx="-nostdinc++ ${includes[*]}"
link="-nostdlib++ -L$lib -lstdc++ -Wl,-rpath,$lib"

common=(-G Ninja -DCMAKE_BUILD_TYPE=Release
  -DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++
  -DCMAKE_OBJC_COMPILER=/usr/bin/clang -DCMAKE_OBJCXX_COMPILER=/usr/bin/clang++
  "-DCMAKE_CXX_FLAGS=$cxx" "-DCMAKE_OBJCXX_FLAGS=$cxx"
  "-DCMAKE_EXE_LINKER_FLAGS=$link" "-DCMAKE_SHARED_LINKER_FLAGS=$link" "-DCMAKE_MODULE_LINKER_FLAGS=$link"
  -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prefix"
  -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON)
! command -v ccache >/dev/null || common+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache
  -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_OBJC_COMPILER_LAUNCHER=ccache -DCMAKE_OBJCXX_COMPILER_LAUNCHER=ccache)

# build <модуль> <sha256 исходников> [ключи cmake]
stamp=
build() {
  local module=$1 sum=$2 file=$1-everywhere-src-$version
  shift 2
  # В отметке и ключи этого модуля, и отметка прежнего: пересобран qtbase --
  # пересобираются и те, кто на нём стоит.
  stamp=$(printf '%s\n' "$stamp" "$sum" "${common[@]}" "$@" | shasum -a 256 | cut -d' ' -f1)
  [[ $(cat "$prefix/.built/$module" 2>/dev/null) != "$stamp" ]] || { echo "== $module: уже собран"; return 0; }
  echo "== $module"
  curl -fsSL --retry 5 -o "$work/$file.tar.xz" \
    "https://download.qt.io/official_releases/qt/${version%.*}/$version/submodules/$file.tar.xz"
  echo "$sum  $work/$file.tar.xz" | shasum -a 256 -c -
  rm -rf "${work:?}/$module" "${work:?}/$file"
  tar -xf "$work/$file.tar.xz" -C "$work"
  cmake -S "$work/$file" -B "$work/$module" "${common[@]}" "$@"
  cmake --build "$work/$module" --parallel "$(sysctl -n hw.ncpu)"
  cmake --install "$work/$module"
  rm -rf "${work:?}/$module" "${work:?}/$file" "$work/$file.tar.xz"
  echo "$stamp" > "$prefix/.built/$module"
}

# Без фреймворков: GCC находит обычные заголовки и библиотеки сам. Сторонние
# библиотеки -- те, что внутри Qt: из Homebrew приехали бы лишние зависимости.
build qtbase 46de0710b594945a5d446ae44354daa386141c6903c53781b2ca547bc62f8f8f \
  -DFEATURE_framework=OFF -DFEATURE_sql=OFF -DFEATURE_dbus=OFF -DFEATURE_glib=OFF \
  -DFEATURE_openssl=OFF -DFEATURE_securetransport=ON -DFEATURE_icu=OFF -DFEATURE_zstd=OFF \
  -DFEATURE_system_zlib=OFF -DFEATURE_system_png=OFF -DFEATURE_system_jpeg=OFF \
  -DFEATURE_system_freetype=OFF -DFEATURE_system_harfbuzz=OFF -DFEATURE_system_pcre2=OFF \
  -DFEATURE_system_doubleconversion=OFF -DFEATURE_system_libb2=OFF
build qtsvg 9bdf6fa4b5a2d91c3eaa2edd12263fdff0ae19d0ac25d3c99946cd4189a07123
# Нужен один модуль Qml -- движок скриптов. Без qtshadertools Quick не
# собирается сам, и это то, что надо.
build qtdeclarative 6d6db328a02ae3bb0b1e6944aeef8dfe44cd6b55ab59b1708bbf0400f5759cb5
# Только lupdate и lrelease.
build qttools 524ca79ee653fa36d4644ce66a5c0825930ee2550ff1d0987e703a66fd6c61ec \
  -DFEATURE_assistant=OFF -DFEATURE_designer=OFF -DFEATURE_distancefieldgenerator=OFF \
  -DFEATURE_kmap2qmap=OFF -DFEATURE_pixeltool=OFF -DFEATURE_qdbus=OFF -DFEATURE_qdoc=OFF \
  -DFEATURE_qtattributionsscanner=OFF -DFEATURE_qtdiag=OFF -DFEATURE_qtplugininfo=OFF -DFEATURE_clang=OFF

# GCC не понимает _Pragma внутри списка параметров; на код это не влияет.
sed -i '' 's/QT_IGNORE_DEPRECATIONS(NSOpenGLContext)/NSOpenGLContext/' "$prefix/include/QtGui/qopenglcontext_platform.h"

# Ради чего всё: libc++ в Qt быть не должно.
bad=$(find "$prefix" -name '*.dylib' -type f -exec sh -c 'otool -L "$1" | grep -q "libc++\.1" && echo "$1"' _ {} \;)
[[ -z $bad ]] || { echo "связаны с libc++:"; echo "$bad"; exit 1; }
