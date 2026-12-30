# Examples

Full texts to start from. The same files are in the `examples/scripts` folder next to the program: the build checks them, so they work.

Copy a file to the [scripts folder](index.md#where-the-scripts-are) — each example says where exactly — or paste the text into a new script in the [editor](editor.md).

## Your own output

The simplest [generation script](generate.md): approach, plunge, path, retract — again on every depth pass. Above each path there is a comment with its length.

**File:** `generate/simple.js`. **How to run it:** put it next to `common_gcode.js` and choose it in the [settings](help:gcode/settings.md#operation-tabs) of the operation, the **G-code generation script:** field.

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

## Changing a path before output

The points of a path can be changed: `file.pathLines()` writes the result. Here every closed contour starts in its lower left corner, so that the mark of the plunge is always in the same place.

**File:** `generate/corner-start.js`. **How to run it:** the same way, for a profile.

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

## Going around a clamp

What would run into a clamp is cut out of the paths, and the cutter is lifted there. This takes boolean operations: the zones are united, inflated by the cutter radius and subtracted from the lines.

**File:** `generate/clamp.js`. **How to run it:** the same way; put your own clamps into the `clamps` list.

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

## Your own post

A [postprocessor](postprocessor.md) for grbl with a pause for the spindle to speed up. The pause is an option: it is shown in the settings.

**File:** `posts/my-grbl.js`. **How to run it:** put it in `scripts/posts` and choose **My grbl** in the list of postprocessors.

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

## Hook script: short pocket loops

A [hook script](hooks.md) that drops the loops of a pocket not worth a plunge.

**File:** `hooks/pocketoffset.js`. **How to run it:** put it in `scripts/hooks`; the option appears in the pocket form.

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

A bigger example is [dog-bones in profile corners](hooks.md#example-dog-bones-in-profile-corners). It comes with the program: `scripts/hooks/examples/profile.js`.

## Toolpath script: clearing around the part

A [toolpath script](toolpaths.md) that builds a frame around everything selected, subtracts the parts from it and clears the rest as a pocket.

**File:** `toolpaths/clear-around.js`. **How to run it:** put it in `scripts/toolpaths`; it appears in the [Scripted](help:gctoolpath/index.md) form.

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

## Shape: a flange

A [shape](shapes.md) drawn contour by contour: a disk, holes around a circle, a slot.

**File:** `shapes/flange.js`. **How to run it:** put it in `scripts/shapes`; it appears in the **Script:** list of the [shape](help:shscript/index.md).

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

In an operation, the contours inside the outer circle become holes: nesting is worked out over all selected contours (see [Shapes in operations](help:shape/index.md#shapes-in-operations)).

## Shape by boolean operations

A bracket: the bodies are united, the holes are subtracted, and the outline comes out by itself.

**File:** `shapes/bracket.js`. **How to run it:** the same way as the flange.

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

## A plate from the command line

Not JavaScript but a [script of commands](help:ggeasy/cli.md): a STEP model, drilling, grooves, the outline and threads from both sides, sixteen programs in one run. The files are in the `examples/plate` folder next to the program, together with the tools.

```
cd examples/plate
GGEasy --batch --script plate.txt
```
