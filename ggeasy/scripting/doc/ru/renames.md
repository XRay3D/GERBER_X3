# Переименования

В версии 1.1.0 имена и типы стали одинаковыми во всех скриптах, а прежние убраны. Эта страница — для тех, у кого есть свои скрипты, написанные под 1.0.1 или раньше.

Старый скрипт останавливается с ошибкой, в которой названо новое имя: `tool.lenght is gone, use tool.length`. УП с такой ошибкой не сохраняется. Встроенные скрипты программа обновила сама; если вы их правили, прежний файл лежит в `scripts/backup`.

| Было | Стало | Где |
|---|---|---|
| `tool.lenght` | `tool.length` | генерация, посты |
| `tool.stepover` | `tool.stepOver` | генерация, посты |
| `tool.oneTurnCut`, `file.toolOneTurnCut` | `tool.feedPerTurn` | генерация, посты |
| `tool.type` — число | `tool.type` — строка: `"drill"`, `"endMill"`, `"engraver"`, `"laser"`, `"threadMill"` | генерация, посты |
| `file.toolDiameter`, `tp.toolDiameter` | `file.tool.diameter`, `tp.tool.diameter` | генерация, сценарии, вставки |
| `file.toolLength` | `file.tool.length` | генерация |
| `properties.clearence` | `properties.clearance` | генерация, посты |
| `properties.tailing` | `properties.tiling` | генерация, посты |
| `path[i]`, `path.length` — число точек | `path.points[i]`, `path.points.length` | генерация |
| `path.perimeter` | `path.length` — миллиметры | генерация |
| `point.cx`, `point.cy` | `geo.arcCenter(a, b)` | генерация |
| `point.type` | `point.bulge` предыдущей точки | генерация |
| `file.savePathLines(i, j, reversed, perimeter, depth)` | `file.pathLines(path, depth)`; обратный ход — `path.reversed()` | генерация |
| `file.fullRetract` | `file.options.retract` — [параметр](option.md) скрипта сверловки, `"full"` или `"short"` | генерация |
| `ext.lines(id, perimeter, depth)` | `file.pathLines(path, depth)` | мостики профиля |
| `ext.reverse(id)`, `ext.perimeter(id)` | `path.reversed()`, `path.length` | мостики профиля |
| `ext.chain(i, j)`, `ext.split(id)` | `ext.chain(path)`, `ext.split(path)`: пути вместо номеров | мостики профиля |
| `tp.region(…)`, `tp.lines(…)` | `geo.region(…)`, `geo.lines(…)` | сценарии, вставки |
| `tp.unite`, `tp.subtract`, `tp.intersect` | `geo.unite`, `geo.subtract`, `geo.intersect` | сценарии, вставки |
| `tp.join(bodies)` | `geo.unite(bodies)` | сценарии, вставки |
| `region.union(other)` | `region.unite(other)` | сценарии, вставки |
| `lines.reverse()` | `lines.reversed()` | сценарии, вставки |
| `lines.clip(region, "difference")` | `lines.subtract(region)` | сценарии, вставки |
| `lines.clip(region, "intersection")` | `lines.intersect(region)` | сценарии, вставки |
| `tp.convent` | `tp.direction == "conventional"` | сценарии, вставки |
| `tp.polar`, `tp.bulge`, `tp.deg2rad`, `tp.rad2deg` | `geo.polar`, `geo.bulge`, `geo.deg2rad`, `geo.rad2deg` | сценарии, вставки |
| `sh.polar`, `sh.bulge`, `sh.deg2rad`, `sh.rad2deg` | `geo.polar`, `geo.bulge`, `geo.deg2rad`, `geo.rad2deg` | фигуры |
| `var params = { a: { value: 1, description: "A" } }` | `var options = [{ name: "a", type: "number", default: 1, label: "A" }]` | фигуры |

## Что ещё изменилось

- `tool.diameter` — везде диаметр **на глубине реза**. Раньше в генерации и постах это был диаметр из базы.
- Параметры фигуры без `min` ограничены снизу нулём, а не −1 000 000.
- У сценариев и вставок булевы операции принимают путь и массив, а не только область.

- Отскок сверла и порядок фрезерования профиля стали [параметрами](generate.md#параметры) скриптов `drilling.js` и `profile.js`. Выбранное в настройках сохраняется. В сценариях командной строки вместо `set drill-retract=short` пишется `gcode-script drilling retract=short`.

## До и после

```js
// было
for (var j = 0; j < pathss[i].length; j++) {
    var path = pathss[i][j];
    file.startPath(path[0].x, path[0].y);
    appendLines(file, file.savePathLines(i, j, false, path.perimeter, z));
}
```

```js
// стало
pathss[i].forEach(function (path) {
    file.startPath(path.points[0].x, path.points[0].y);
    appendLines(file, file.pathLines(path, z));
});
```

## См. также

- [Все классы](classes.md), [все функции](functions.md)
