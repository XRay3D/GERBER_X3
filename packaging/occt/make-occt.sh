#!/bin/bash
# Собирает Open CASCADE для модуля STEP -- одинаково под Linux, Windows и macOS.
# make-occt.sh <каталог установки>
#
# Готовые пакеты есть, но в них Open CASCADE целиком: вместе с просмотром она
# тянет VTK, FFmpeg, Tk и FreeType -- сотни мегабайт рядом с программой. Модулю
# нужны только чтение STEP и построение сетки, поэтому собираются TKDESTEP,
# TKMesh и то, на чём они стоят, статически: модуль остаётся одним файлом.
#
# Компилятор -- из CC и CXX. На macOS -- clang из Xcode: в сборке есть файлы на
# Objective-C++, а GCC их не соберёт. Заголовки C++ при этом от GCC, как у Qt
# (packaging/macos/make-qt.sh): стандартная библиотека у программы одна.
#
# WORK задаёт каталог сборки.
set -euo pipefail
[[ $# -eq 1 ]] || { echo "использование: $0 <каталог установки>" >&2; exit 1; }
version=7.9.3
sum=5ecf094ec6b12d5413dfb851d8c3590c354058aee556e32e408bdfbf8c357d57
prefix=$1
work=${WORK:-$(mktemp -d)}
mkdir -p "$work" "$prefix"
work=$(cd "$work" && pwd -P)
tag=V${version//./_}

curl -fsSL --retry 5 -o "$work/occt.tar.gz" "https://github.com/Open-Cascade-SAS/OCCT/archive/refs/tags/$tag.tar.gz"
if command -v sha256sum >/dev/null; then sha256sum -c - <<< "$sum  $work/occt.tar.gz"
else shasum -a 256 -c - <<< "$sum  $work/occt.tar.gz"; fi
rm -rf "${work:?}/src" "${work:?}/build"
mkdir "$work/src"
tar -xzf "$work/occt.tar.gz" -C "$work/src" --strip-components 1

flags="-w"
args=(-G Ninja -DCMAKE_BUILD_TYPE=Release)
case $(uname -s) in
  Darwin)
    gcc=$(brew --prefix gcc)/bin/g++-16
    includes=
    while read -r dir; do
      includes+=" -isystem $(cd "$dir" && pwd)"
    done < <("$gcc" -E -x c++ -v /dev/null 2>&1 | sed -n '/#include <...>/,/End of search/p' | grep '/c++/')
    [[ -n $includes ]] || { echo "у $gcc нет заголовков C++" >&2; exit 1; }
    flags="-nostdinc++$includes $flags"
    # Open CASCADE сама ставит clang стандартную библиотеку из macOS.
    sed -i '' 's/-stdlib=libc++ //' "$work/src/adm/cmake/occt_defs_flags.cmake"
    args+=(-DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++)
    jobs=$(sysctl -n hw.ncpu) ;;
  MINGW*|MSYS*)
    # Компилятор и cmake -- программы Windows: пути им нужны в её виде.
    prefix=$(cygpath -m "$prefix") work=$(cygpath -m "$work")
    # Прибитая версия Windows 7 спорит с заголовками MinGW; так же и в пакете MSYS2.
    sed -i '/add_definitions(-D_WIN32_WINNT=0x0601)/d' "$work/src/adm/cmake/occt_defs_flags.cmake"
    args+=(-DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++)
    jobs=$(nproc) ;;
  *)
    args+=(-DCMAKE_C_COMPILER="${CC:-gcc}" -DCMAKE_CXX_COMPILER="${CXX:-g++}" -DUSE_XLIB=OFF)
    jobs=$(nproc) ;;
esac
for module in FoundationClasses ModelingData ModelingAlgorithms Visualization ApplicationFramework DataExchange Draw DETools; do
  args+=("-DBUILD_MODULE_$module=OFF")
done

cmake -S "$work/src" -B "$work/build" "${args[@]}" \
  "-DCMAKE_CXX_FLAGS=$flags" -DCMAKE_C_FLAGS=-w \
  -DCMAKE_INSTALL_PREFIX="$prefix" -DINSTALL_DIR_LAYOUT=Unix \
  -DBUILD_LIBRARY_TYPE=Static "-DBUILD_ADDITIONAL_TOOLKITS=TKDESTEP;TKMesh" \
  -DBUILD_RELEASE_DISABLE_EXCEPTIONS=OFF -DBUILD_DOC_Overview=OFF -DUSE_TK=OFF -DUSE_FREETYPE=OFF
cmake --build "$work/build" --parallel "$jobs"
cmake --install "$work/build" >/dev/null
rm -rf "${work:?}/src" "${work:?}/build" "$work/occt.tar.gz"
[[ -e $prefix/lib/libTKDESTEP.a ]] || { echo "нет $prefix/lib/libTKDESTEP.a" >&2; exit 1; }
echo "Open CASCADE $version: $(du -sh "$prefix" | cut -f1)"
