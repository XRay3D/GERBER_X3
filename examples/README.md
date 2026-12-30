# Примеры / Examples

## plate

Алюминиевая плита 101 × 170 × 12 мм из модели STEP, обработка с двух сторон:
сверловка, пазы, цековки, периметр и резьба M3 и M5. Всё считает один
[сценарий](plate/plate.txt) командной строки; инструменты — в `tools.json` рядом.

```
cd examples/plate
GGEasy --batch --script plate.txt
```

УП появятся в папке `gcode`, проект — в `plate.g2g`. Без `--batch` остаётся
открытым окно программы. Для модели нужен модуль STEP (`file_step` в `plugins`).

Режимы резания в `tools.json` — для жёсткого крепления и 12 000 об/мин. Проверьте их
для своего станка.

An aluminium plate, 101 × 170 × 12 mm, from a STEP model, machined from both sides:
drilling, grooves, counterbores, the outline, M3 and M5 threads. It is all made by one
command line [script](plate/plate.txt); the tools are in `tools.json` next to it.

The toolpaths are written to the `gcode` folder and the project to `plate.g2g`.
Without `--batch` the window of the program stays open. The model needs the STEP
module (`file_step` in `plugins`).

The cutting data in `tools.json` is for a rigid setup and 12 000 rpm. Check it for
your machine.

## scripts

Небольшие скрипты на каждый случай: свой вывод УП, пост, вставка, сценарий обработки,
фигуры. Описаны в справке, «Скрипты» → «Примеры».

Small scripts of every kind: G-code output, a post, a hook, a toolpath script, shapes.
They are described in the help, Scripting → Examples.
