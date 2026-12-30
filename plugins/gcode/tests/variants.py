#!/usr/bin/env python3
"""Сценарий со всеми видами УП во всех вариантах для GGEasy --batch --script -.

    variants.py каталог [--bottom] [--tiles] [--only=команда] [--part=1/8] | GGEasy --batch --script -

Пишет в каталог проект и УП: grbl/, grblhal/ и grblhal-options/, где параметры
поста не как по умолчанию. Проверяет их
gcode_check. Перекос осей -- настройка станка, её задают файлом настроек.
Все прогоны (низ платы, копии, перекос) делает check_variants.sh.
"""
import itertools
import pathlib
import sys

out = pathlib.Path(sys.argv[1])
board = pathlib.Path(__file__).resolve().parent / "board"
bottom, tiles = "--bottom" in sys.argv, "--tiles" in sys.argv
options = dict(arg[2:].split("=", 1) for arg in sys.argv if arg.startswith("--") and "=" in arg)
only = options.get("only")
part, parts = map(int, options.get("part", "1/1").split("/"))
number = 0


def say(line):
    print(line)


def taken(kind):
    """Очередной номер -- у каждого варианта, чтобы имена не зависели от выбранной части."""
    global number
    number += 1
    return number % parts == part - 1 and (not only or only == kind)


def make(kind, **params):
    if not taken(kind):
        return
    text = " ".join(f'{k.replace("__", ".").replace("_", "-")}="{v}"' for k, v in params.items() if v is not None)
    say(f"{kind} {text} name=v{number:03}-{kind} allow-errors=yes")


def every(**lists):
    for values in itertools.product(*lists.values()):
        yield dict(zip(lists, values))


yes = ("yes", "no")
turns = ("climb", "conventional")
finishing = ({}, dict(finish="yes"), dict(finish="yes", finish_mode="steps", allowance=0.05))

say(f'tools file="{board}/tools.json"')
suffix = "-bottom" if bottom else ""
copper, frame = f"copper{suffix}.gbr", f"frame{suffix}.gbr"
say(f'open "{board}/{copper}" "{board}/{frame}" "{board}/outline.gbr" "{board}/holes.drl" "{board}/panel.dxf"')
say("set copper=0.035 board=1.5 home=-5,-5 zero=0,0")
if tiles:
    say("set steps=2,2 space=6,6")

# Профиль: контур платы, медь, линии чертежа.
say("select outline.gbr")
for v in every(side=("outside", "inside", "on"), direction=turns, spiral=yes):
    for finish in finishing if v["side"] != "on" else ({},):
        make("profile", tool="mill 1", depth="board", **v, **finish)
for v in every(side=("outside", "inside"), bridge_height=(0.3, 1.0, 1.5), spiral=yes, bridge_length=(1, 3)):
    make("profile", tool="mill 1", depth="board", bridges=4, **v)
for v in every(bridge_placement=("horizontal", "vertical", "both", "distance"), finish=yes):
    make("profile", tool="mill 1", depth=1.7, bridges=8 if v["bridge_placement"] == "distance" else 2, **v)
for v in every(side=("outside", "inside"), trimming=yes):
    make("profile", tool="mill 2", depth="board", **v)
say(f"select {copper}")
for v in every(tool=("V 60", "V 30", "mill 0.4", "laser 0.1"), side=("outside", "inside"), direction=turns, depth=("copper", 0.3)):
    make("profile", **v)
make("profile", tool="V 60", depth=0.5, finish="yes")
say("select panel.dxf")
for v in every(open_side=("around", "right", "left"), spiral=yes, finish=yes, tool=("mill 1", "mill 2")):
    make("profile", depth=1.2, side="outside", **v)
for v in every(side=("inside", "on"), spiral=yes, tool=("mill 1", "mill 2")):
    make("profile", depth=1.2, **v)
for v in every(trimming=yes, spiral=yes):
    make("profile", depth=1.2, tool="mill 1", side="on", **v)

# Карманы, растр, штриховка: поле вокруг меди и внутренность выреза.
areas = ((f"{copper} {frame}", "outside", 0.4), ("outline.gbr", "inside", 1.2), ("panel.dxf", "inside", 1.0))
for files, side, depth in areas:
    say(f"select {files}")
    for v in every(tool=("mill 0.4", "mill 1", "mill 2"), direction=turns, steps=(0, 1, 2, 5)):
        make("pocket-offset", depth=depth, side=side, **v)
    for finish in finishing[1:]:
        for steps in (0, 2):
            make("pocket-offset", depth=depth, side=side, tool="mill 1", steps=steps, **finish)
    for skip in (0, 2):
        for finish in finishing:
            if skip and finish: # чистовому тупики нужны все
                continue
            if not taken("pocket-offset"):
                continue
            text = " ".join(f"{k.replace('_', '-')}={v}" for k, v in finish.items())
            say(f'pocket-offset tool="mill 2" tool="mill 1" tool="mill 0.4" depth={depth} side={side} {text or f"skip-short={skip}"}'
                f" name=v{number:03}-pocket-multi allow-errors=yes")
    for v in every(tool=("mill 0.4", "mill 1"), angle=(0, 37, 90, 135), profile=("none", "first", "last")):
        make("pocket-raster", depth=depth, side=side, **v)
        make("cross-hatch", depth=depth, side=side, step=1.7, **v)
    for finish in finishing[1:]:
        make("pocket-raster", depth=depth, side=side, tool="mill 1", **finish)
        make("cross-hatch", depth=depth, side=side, tool="mill 1", step=2.5, **finish)
    for v in every(tool=("laser 0.1", "laser spot"), angle=(0, 45), one_way=yes, mode=("hldi",)):
        make("pocket-raster", depth=0.01, side=side, acceleration=500, **v)
    make("pocket-raster", depth=0.01, side=side, tool="laser spot", spot_angle="yes", mode="hldi", acceleration=500)
    make("pocket-raster", depth=0.01, side=side, tool="laser 0.1")

# Вороной и терморазгрузки.
say(f"select {copper}")
for v in every(tool=("V 60", "mill 0.4"), solver=("boost", "jc")):
    for width in (0, 0.8, 1.5):
        make("voronoi", depth=0.1, width=width, **v)
    make("voronoi", depth=0.1, narrow="yes", narrow_gap=0.6, **v)
for v in every(tool=("V 60", "mill 0.4"), count=(2, 4), angle=(0, 45), ignore_copper=yes):
    make("thermal", depth="copper", file=copper, **v)
make("thermal", depth=0.3, file=copper, tool="V 60", path="yes", pour="yes", area_max=1000)

# Отверстия.
say("select none")
for v in every(depth=("board", 1.8, 3.4)):
    make("drilling", file="holes.drl", missing="skip", **v)
    make("drilling", file="holes.drl", missing="skip", slot__1="mill 1", tool__3__2="drill 2.5", **v)
    make("drilling", file="holes.drl", missing="skip", tool="drill 0.8", holes=0.8, **v)
for v in every(operation=("pocket", "profile"), tool=("mill 0.4", "mill 1"), direction=turns):
    for finish in finishing:
        make("drilling", file="holes.drl", depth="board", missing="skip", **v, **finish)
for v in every(side=("inside", "outside", "on"), direction=turns):
    make("drilling", file="holes.drl", operation="profile", tool="mill 1", depth="board", missing="skip", **v)

# Резьба.
for v in every(side=("inside", "outside"), hand=("right", "left"), start=("top", "bottom"), starts=(1, 2), circle=yes, chamfer=yes):
    make("threading", file="holes.drl", depth=4, holes="2.5,3.2", tool__2__5="thread 1.1", tool__3__2="thread 1.8", **v)

# Тела почти вплотную: на пересёкшихся хордах диаграмма Вороного портилась вся.
say(f'open "{board}/close.gbr"')
say("select close.gbr")
for v in every(width=(0, 0.8), tool=("V 60", "mill 0.4")):
    make("voronoi", depth=0.1, **v)

# Программная обработка: сценарии scripts/toolpaths. В конце, чтобы номера
# остальных вариантов не съехали.
say(f"select {copper}")
for v in every(tool=("V 60", "mill 0.4"), passes=(1, 3), direction=turns):
    make("toolpath", script="isolation", depth=0.1, **v)
for v in every(tool=("mill 0.4", "mill 1"), side=("inside", "outside"), direction=turns):
    make("toolpath", script="pocket", depth=0.4, **v)
for v in every(tool=("mill 0.4", "laser 0.1"), side=("inside", "outside"), angle=(0, 37), walls=("off", "first", "last")):
    make("toolpath", script="hatch", depth=0.1, **v)

say(f'save-project "{out}/all.g2g"')
say(f'save-gcode "{out}/grbl" post=grbl')
# С коротким отскоком сверла: проходы через полный выход циклом не пишутся.
say("gcode-script drilling retract=short")
say(f'save-gcode "{out}/grblhal" post=grblhal')
# У grblHAL всё, что по умолчанию выключено; циклы и витки -- наоборот.
say('post grblhal drill-cycles=no helical-turns=no spindle=M4 spindle-pause=2.5 coolant="M7 M8" air-assist=M8 '
    'tool-change=yes work-offset=G55 parking=G28 start-lines="(start)\\nM0" end-lines="G4 P1"')
say(f'save-gcode "{out}/grblhal-options"')
