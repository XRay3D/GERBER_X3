#!/usr/bin/env python3
"""Плагины обработок не зависят ни друг от друга, ни от плагинов фигур.

    check_independent.py каталог-plugins

Общее у них -- только ядро (plugins/gcode/gc_*, plugins/shape/abstract_shape.h):
плагин, который включает заголовок соседа или линкуется с ним, без этого соседа
не работает, а его УП некому ни править, ни пересчитать.
"""
import pathlib
import re
import sys

plugins = pathlib.Path(sys.argv[1])
gcode = plugins / "gcode"
# Каталог плагина -- тот, где лежит CMakeLists.txt с описанием плагина.
owners = {p.parent for group in (gcode, plugins / "shape") for p in group.glob("*/CMakeLists.txt")
          if "description.json" in p.read_text(encoding="utf-8")}
include = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
failed = False

for plugin in sorted(p for p in owners if p.parent == gcode):
    others = owners - {plugin}
    foreign = {h.name: other for other in others for h in other.glob("*.h")}
    own = {h.name for h in plugin.glob("*.h")}
    for source in sorted([*plugin.glob("*.h"), *plugin.glob("*.cpp")]):
        for name in include.findall(source.read_text(encoding="utf-8", errors="replace")):
            path = pathlib.PurePosixPath(name)
            # "circle/shape.h" -- каталог соседа назван прямо; "profile.h" -- по имени файла.
            owner = next((o for o in others if o.name in path.parts[:-1]), None)
            if owner is None and len(path.parts) == 1 and path.name not in own:
                owner = foreign.get(path.name)
            if owner is not None:
                print(f"{source.relative_to(plugins)}: includes {name} of the plugin {owner.relative_to(plugins)}")
                failed = True
    cmake = (plugin / "CMakeLists.txt").read_text(encoding="utf-8")
    cmake = re.sub(r"#\[\[.*?\]\]|#[^\n]*", "", cmake, flags=re.S)
    for other in others:
        # Цели соседа: gc_<имя> (расчёт) и gc<имя> (сам плагин).
        if re.search(rf"\bgc_?{re.escape(other.name)}\b", cmake):
            print(f"{plugin.relative_to(plugins)}/CMakeLists.txt: uses a target of the plugin {other.relative_to(plugins)}")
            failed = True

sys.exit(1 if failed else 0)
