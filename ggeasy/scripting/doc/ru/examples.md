# Примеры

Полные тексты, которые можно взять за основу. Те же файлы лежат в папке `examples/scripts` рядом с программой: их проверяет сборка, поэтому они работают.

Скопируйте файл в [папку скриптов](index.md#где-лежат-скрипты) — куда именно, сказано у каждого примера — или вставьте текст в новый скрипт [редактора](editor.md).

## Свой вывод УП

Простейший [скрипт генерации](generate.md): подвод, врезание, путь, отход — и так на каждом проходе по глубине. Над каждым путём — комментарий с его длиной.

**Файл:** `generate/simple.js`. **Как запустить:** положите рядом с `common_gcode.js` и выберите в [настройках](help:gcode/settings.md#вкладки-обработок) обработки, поле **Скрипт построения G-кода**.

```js
// Your own output in its simplest form: approach, plunge, path, retract --
// again on every depth pass.

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    var depths = file.getDepths();
    forEachTile(file, function (file, groups) {
        groups.forEach(function (paths) {
            paths.forEach(function (path, number) {
                file.addLine(file.comment("path " + (number + 1) + ", " + path.length.toFixed(1) + " mm"));
                depths.forEach(function (z) {
                    file.startPath(path.points[0].x, path.points[0].y);
                    plungeTo(file, z);
                    appendLines(file, file.pathLines(path));
                    file.endPath();
                });
            });
        });
    });
}
```

## Правка пути перед выводом

Точки пути можно менять: `file.pathLines()` запишет то, что получилось. Здесь каждый замкнутый контур начинается в левом нижнем углу, чтобы след врезания был всегда в одном месте.

**Файл:** `generate/corner-start.js`. **Как запустить:** так же, для профиля.

```js
// Changes a path before it is written: every closed contour starts in its lower
// left corner, so that the mark of the plunge is always in the same place.

function fromCorner(path) {
    if (!path.closed) return path;
    var points = path.points, best = 0;
    for (var i = 1; i < points.length; ++i)
        if (points[i].x + points[i].y < points[best].x + points[best].y) best = i;
    // The bulge belongs to the segment that starts at the point and moves with it.
    path.points = points.slice(best).concat(points.slice(0, best));
    return path;
}

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    forEachTile(file, function (file, groups) {
        millingProfileTile(file, groups.map(function (paths) { return paths.map(fromCorner); }), file.getDepths());
    });
}
```

## Объезд прижима

Из путей вырезается то, что попало бы в прижим, и над ним фреза поднимается. Нужны булевы операции: зоны складываются, раздуваются на радиус фрезы и вычитаются из линий.

**Файл:** `generate/clamp.js`. **Как запустить:** так же; впишите свои прижимы в список `clamps`.

```js
// Goes around the clamps: what would run into them is cut out of the paths, and
// the tool is lifted there. The clamps are given in the coordinates of the scene.

var clamps = [
    geo.circle(0, 10, 6),                 // x, y, diameter
    geo.rectangle(30, 10, 8, 5),          // x, y of the centre, width, height
];

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    // The centre of the tool stays away by its radius and 0.5 mm more.
    var keepOut = geo.unite(clamps).offset(file.tool.diameter + 1);
    forEachTile(file, function (file, groups) {
        var free = [];
        groups.forEach(function (paths) {
            geo.lines(paths).subtract(keepOut).forEach(function (path) { free.push([path]); });
        });
        millingProfileTile(file, free, file.getDepths());
    });
}
```

## Свой пост

[Постпроцессор](postprocessor.md) для grbl с паузой на разгон шпинделя. Пауза — параметр: её видно в настройках.

**Файл:** `posts/my-grbl.js`. **Как запустить:** положите в `scripts/posts` и выберите **My grbl** в списке постпроцессоров.

```js
// A post for your own machine: grbl with a pause for the spindle to speed up.
// Shown in the settings as "My grbl" together with its option.

var post = {
    name: "My grbl",
    description: "grbl 1.1 with a pause after the start of the spindle",
    extension: "nc",
    comment: ";",
    arcs: "ij",

    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?F?S?",   arc: "G?X?Y?I+J+F?S?" },
    },

    options: [
        { name: "pause", type: "number", min: 0, max: 60, step: 0.5, decimals: 1, default: 3,
          label: { en: "Pause for the start, s", ru: "Пауза на разгон, с" } },
    ],

    header: function (ctx) {
        var lines = [";" + ctx.tool.name + ", D" + ctx.tool.diameter.toFixed(2), "G21 G17 G90"];
        if (!ctx.laser) {
            lines.push("M3 S" + ctx.spindleSpeed);
            if (ctx.options.pause > 0) lines.push("G4 P" + ctx.options.pause);
        }
        return lines;
    },
    footer:     ["M5", "M30"],
    spindleOn:  function (ctx) { return "M3 S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function (ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",
};
```

## Вставка: короткие витки кармана

[Вставка](hooks.md) выбрасывает из кармана витки, ради которых не стоит врезаться.

**Файл:** `hooks/pocketoffset.js`. **Как запустить:** положите в `scripts/hooks`; параметр появится в форме кармана.

```js
// Drops the loops of a pocket that are too short to be worth a plunge.
// The name of the file is the name of the operation: this one is for Pocket.

var options = [
    { name: "minLength", type: "number", min: 0, max: 100, step: 0.5, decimals: 1, default: 5,
      label: { en: "Loops from, mm", ru: "Витки от, мм" } },
];

function loops(lines, p, tp) {
    return lines.filter(function (path) { return path.length >= p.minLength; });
}
```

Пример побольше — [кости в углах профиля](hooks.md#пример-кости-в-углах-профиля). Он поставляется с программой: `scripts/hooks/examples/profile.js`.

## Сценарий: расчистка вокруг детали

[Сценарий](toolpaths.md) строит рамку вокруг всего выделенного, вычитает из неё детали и выбирает остальное карманом.

**Файл:** `toolpaths/clear-around.js`. **Как запустить:** положите в `scripts/toolpaths`; он появится в форме [«По сценарию»](help:gctoolpath/index.md).

```js
// Clears the field around the part: a frame is built around everything selected,
// the parts are subtracted from it, and the rest is a pocket.

var uses = ["direction"];

var options = [
    { name: "margin", type: "number", min: 0.5, max: 100, step: 1, decimals: 1, default: 5,
      label: { en: "Field around the part, mm", ru: "Поле вокруг детали, мм" } },
];

function build(p, tp) {
    var part = tp.source().solid();
    if (part.empty) tp.error("select closed contours");
    var box = part.bounds;
    var frame = geo.region(geo.rectangle(box.left + box.width / 2, box.top + box.height / 2,
                                         box.width + 2 * p.margin, box.height + 2 * p.margin));
    var field = frame.subtract(part);
    // The tool may leave the frame but not touch the part.
    var centre = frame.subtract(part.offset(tp.tool.diameter));
    tp.setPasses(centre.loops(-tp.tool.stepOver).stack());
    tp.area(field);
    tp.strategy = "pocket";
}
```

## Фигура: фланец

[Фигура](shapes.md), нарисованная контур за контуром: круг, отверстия по окружности, паз.

**Файл:** `shapes/flange.js`. **Как запустить:** положите в `scripts/shapes`; он появится в списке **Скрипт:** [фигуры](help:shscript/index.md).

```js
// A flange: a disk with holes around a circle and a slot in the center.

var options = [
    { name: "diameter", type: "number", min: 1, max: 1000, step: 1, decimals: 2, default: 40,
      label: { en: "Outer diameter, mm", ru: "Наружный диаметр, мм" } },
    { name: "holes", type: "number", min: 0, max: 100, step: 1, decimals: 0, default: 6,
      label: { en: "Holes", ru: "Отверстий" } },
    { name: "pcd", type: "number", min: 0, max: 1000, step: 0.5, decimals: 2, default: 30,
      label: { en: "Hole circle diameter, mm", ru: "Диаметр окружности отверстий, мм" } },
    { name: "hole", type: "number", min: 0.1, max: 100, step: 0.1, decimals: 2, default: 3.2,
      label: { en: "Hole diameter, mm", ru: "Диаметр отверстия, мм" } },
    { name: "slot", type: "number", min: 0, max: 500, step: 1, decimals: 2, default: 10,
      label: { en: "Slot length, mm", ru: "Длина паза, мм" } },
];

function build(p, sh) {
    sh.circle(0, 0, p.diameter);

    for (var i = 0; i < p.holes; ++i) {
        var c = geo.polar(p.pcd / 2, 360 * i / p.holes);
        sh.circle(c.x, c.y, p.hole);
    }

    if (p.slot > 0) {                     // a slot with rounded ends
        var h = p.slot / 2, r = 2;
        sh.begin(-h, -r)
          .lineTo(h, -r)
          .arcTo(h, r, 1)                 // a counterclockwise semicircle
          .lineTo(-h, r)
          .arcTo(-h, -r, 1)
          .close();
    }
}
```

В обработке контуры внутри наружного круга станут отверстиями: вложенность разбирается по всем выделенным контурам (см. [Фигуры в обработках](help:shape/index.md#фигуры-в-обработках)).

## Фигура булевыми операциями

Кронштейн: тела сложены, отверстия вычтены, а наружный контур получился сам.

**Файл:** `shapes/bracket.js`. **Как запустить:** так же, как фланец.

```js
// A bracket made by boolean operations: bodies are united, holes are subtracted,
// and the outline comes out by itself.

var options = [
    { name: "length", type: "number", min: 10, max: 500, step: 5, decimals: 1, default: 60,
      label: { en: "Length, mm", ru: "Длина, мм" } },
    { name: "width", type: "number", min: 5, max: 200, step: 1, decimals: 1, default: 16,
      label: { en: "Width, mm", ru: "Ширина, мм" } },
    { name: "hole", type: "number", min: 0.5, max: 100, step: 0.1, decimals: 2, default: 5.2,
      label: { en: "Hole, mm", ru: "Отверстие, мм" } },
    { name: "slot", type: "bool", default: true,
      label: { en: "Slot in the middle", ru: "Прорезь посередине" } },
];

function build(p, sh) {
    var x = p.length / 2;
    var body = geo.unite(geo.rectangle(0, 0, p.length, p.width),
                         geo.circle(-x, 0, p.width),
                         geo.circle(x, 0, p.width));
    var cut = [geo.circle(-x, 0, p.hole), geo.circle(x, 0, p.hole)];
    if (p.slot) cut.push(geo.rectangle(0, 0, x, p.width / 3));
    sh.add(body.subtract(cut));
}
```

## Плита из командной строки

Не JavaScript, а [сценарий команд](help:ggeasy/cli.md): модель STEP, сверловка, пазы, периметр и резьба с двух сторон, шестнадцать УП одним запуском. Файлы — в папке `examples/plate` рядом с программой, вместе с инструментами.

```
cd examples/plate
GGEasy --batch --script plate.txt
```
