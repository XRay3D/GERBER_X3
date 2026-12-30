#!/bin/bash
# Собирает GGEasy.app и образ .dmg для macOS.
# bundle.sh <каталог с GGEasy> <каталог Qt из make-qt.sh> <версия> <образ.dmg> <справка.pdf>...
#
# Раскладка внутри .app -- по правилам Apple (static_libs/common/paths.cpp её
# знает): библиотеки в Frameworks, плагины программы и Qt в PlugIns, остальное
# в Resources. Скрипты в .app не кладутся: они вшиты в программу и при первом
# запуске распаковываются в папку настроек, где их можно править.
#
# bash в macOS -- 3.2, поэтому без ассоциативных массивов и mapfile.
set -euo pipefail
[[ $# -ge 5 ]] || { echo "использование: $0 <каталог GGEasy> <каталог Qt> <версия> <образ.dmg> <справка.pdf>..." >&2; exit 1; }
bin=$1 qt=$2 version=$3 dmg=$4
shift 4
root=$(cd "$(dirname "$0")/../.." && pwd)
min_macos=${MACOSX_DEPLOYMENT_TARGET:-15.0}
gcc_lib=$(dirname "$("$(brew --prefix gcc)/bin/g++-16" -print-file-name=libstdc++.dylib)")

stage=$(mktemp -d)
app=$stage/GGEasy.app
contents=$app/Contents
mkdir -p "$contents"/{MacOS,Frameworks,PlugIns,Resources/licenses}

cp "$bin/GGEasy" "$contents/MacOS/"
cp "$bin/libggcore.dylib" "$contents/Frameworks/"
cp "$bin"/plugins/*.dylib "$contents/PlugIns/"
cp -R "$bin/translations" "$contents/Resources/"
cp "$root/packaging/macos/GGEasy.icns" "$contents/Resources/"
cp -R "$root/LICENSE" "$root/LICENSES" "$root/THIRD-PARTY.md" "$contents/Resources/licenses/"
# Значки программы -- SVG: без iconengines их не видно. tls -- проверка обновлений.
for dir in platforms iconengines imageformats styles tls; do
  mkdir -p "$contents/PlugIns/$dir"
  cp "$qt/plugins/$dir"/*.dylib "$contents/PlugIns/$dir/"
done
printf '[Paths]\nPlugins = PlugIns\nTranslations = Resources/translations\n' > "$contents/Resources/qt.conf"

cat > "$contents/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>GGEasy</string>
  <key>CFBundleDisplayName</key><string>GGEasy</string>
  <key>CFBundleExecutable</key><string>GGEasy</string>
  <key>CFBundleIdentifier</key><string>io.github.xray3d.ggeasy</string>
  <key>CFBundleIconFile</key><string>GGEasy</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>CFBundleShortVersionString</key><string>$version</string>
  <key>CFBundleVersion</key><string>$version</string>
  <key>CFBundleDevelopmentRegion</key><string>en</string>
  <key>CFBundleLocalizations</key><array><string>en</string><string>ru</string></array>
  <key>LSMinimumSystemVersion</key><string>$min_macos</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.graphics-design</string>
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
P
plutil -lint "$contents/Info.plist"

machos() { find "$contents" -type f \( -name '*.dylib' -o -path '*/MacOS/GGEasy' \); }
# Чужие библиотеки файла: всё, кроме системных и его собственного имени.
needed() {
  otool -L "$1" | sed '1d' | awk '{print $1}' | grep -vE '^(/usr/lib|/System)/' \
    | grep -vxF "$(otool -D "$1" | sed '1d')" || true
}
# Полный путь есть у библиотек Homebrew; у Qt, ядра и части Homebrew -- @rpath.
locate() {
  local dir name=${1##*/}
  [[ $1 == @* || ! -e $1 ]] || { echo "$1"; return; }
  for dir in "$qt/lib" "$gcc_lib" "$(brew --prefix)/lib" "$(brew --prefix)"/opt/icu4c*/lib; do
    [[ ! -e $dir/$name ]] || { echo "$dir/$name"; return; }
  done
  echo "нет библиотеки $1" >&2
  return 1
}

# Зависимости -- по спискам самих файлов, пока не перестанут появляться новые.
while :; do
  added=0
  while read -r file; do
    while read -r dep; do
      [[ -n $dep && ! -e $contents/Frameworks/${dep##*/} ]] || continue
      cp -L "$(locate "$dep")" "$contents/Frameworks/${dep##*/}"
      chmod u+w "$contents/Frameworks/${dep##*/}"
      added=1
    done < <(needed "$file")
  done < <(machos)
  [[ $added == 1 ]] || break
done

# Каждый файл ищет соседей только в Frameworks, пути сборочной машины убираются.
# Любая правка портит подпись, а без подписи arm64 файл не запустит, поэтому
# подпись -- последней. Она "ничья" (-): сертификата Apple у проекта нет.
while read -r file; do
  args=()
  while read -r dep; do
    [[ -z $dep ]] || args+=(-change "$dep" "@rpath/${dep##*/}")
  done < <(needed "$file")
  while read -r path; do
    [[ -z $path ]] || args+=(-delete_rpath "$path")
  done < <(otool -l "$file" | awk '/cmd LC_RPATH/{r=1} r&&$1=="path"{print $2; r=0}' | sort -u)
  [[ $file != *.dylib ]] || args+=(-id "@rpath/${file##*/}")
  strip -x "$file" 2>/dev/null || true
  install_name_tool "${args[@]}" -add_rpath @executable_path/../Frameworks "$file" 2>/dev/null \
    || install_name_tool "${args[@]}" -add_rpath @executable_path/../Frameworks "$file"
  codesign --force --sign - "$file" 2>/dev/null
done < <(machos)
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"

for file in Frameworks/libstdc++.6.dylib Frameworks/libQt6Core.6.dylib PlugIns/platforms/libqcocoa.dylib \
  PlugIns/iconengines/libqsvgicon.dylib PlugIns/libgcprofile.dylib PlugIns/libfile_step.dylib Resources/translations/GGEasy_ru.qm; do
  [[ -e $contents/$file ]] || { echo "в программе нет $file" >&2; exit 1; }
done
# Система новее обещанной: на обещанной такой файл не загрузится.
while read -r file; do
  need=$(vtool -show-build "$file" | awk '$1=="minos"{print $2; exit}')
  [[ $(printf '%s\n' "${need:-0}" "$min_macos" | sort -V | tail -n 1) == "$min_macos" ]] \
    || { echo "${file##*/} требует macOS $need" >&2; exit 1; }
done < <(machos)

ln -s /Applications "$stage/Applications"
cp "$@" "$stage/"
cp "$root/packaging/macos/README.txt" "$stage/"
cp -R "$root/examples" "$stage/"
# hdiutil на раннерах изредка отвечает "Resource busy".
for try in 1 2 3 4 5; do
  hdiutil create -quiet -volname GGEasy -srcfolder "$stage" -fs HFS+ -format ULFO -ov "$dmg" && break
  [[ $try != 5 ]] || exit 1
  sleep 10
done
echo "Файлов: $(find "$app" -type f | wc -l), программа: $(du -sh "$app" | cut -f1), образ: $(du -sh "$dmg" | cut -f1)"
rm -rf "$stage"
