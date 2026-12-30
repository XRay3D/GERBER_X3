# Toolpath scripts

A toolpath script is an operation built entirely by a script: a `*.js` file in `toolpaths` in the [scripts folder](index.md#where-the-scripts-are). The [Scripted](help:gctoolpath/index.md) form shows it in the list, builds the tree of options from its description and runs it during the calculation. You do not need to restart GGEasy: the form itself notices a new or changed file. It is convenient to write in the [script editor](editor.md): it suggests the steps and the options.

The script does not write G-code. It builds the paths — where the center of the tool goes — and names a ready output strategy: profile, pocket or raster. The text is made from the paths by the same [generation scripts](generate.md) and [postprocessor](postprocessor.md) as for the built-in operations.

## Script structure

```js
var uses = ["direction"];

var options = [
    { name: "passes", type: "number", min: 1, max: 20, decimals: 0, default: 2,
      label: { en: "Passes", ru: "Проходы" } },
    { name: "overlap", type: "number", min: 0, max: 90, step: 5, decimals: 0, default: 20,
      label: { en: "Overlap, %", ru: "Перекрытие, %" } },
];

function build(p, tp) {
    var copper = tp.source();
    var d = tp.tool.diameter;
    var step = d * (1 - p.overlap / 100);
    for (var i = 0; i < p.passes; ++i)
        tp.cutEach(copper.offset(d + 2 * step * i).contours().order());
    tp.strategy = "profile";
}
```

This is the built-in script `isolation.js`: several passes around the copper, each one farther from it.

| Part | What it is |
|---|---|
| `uses` | Which common fields of the form the script needs: `"side"` — the **Side** group, `"direction"` — the **Direction** group, `"finish"` — the **Finishing pass** group. The form does not show what is not named. Optional |
| `options` | The options of the script: the form builds the tree from them. Optional |
| `build(p, tp)` | The calculation. `p` holds the values of the options (`p.passes`), `tp` is everything else: the selection, the tool, the steps and the result. Required |
| `adjust(p, tool)` | The values of the options for the chosen tool, see [Options fitted to the tool](#options-fitted-to-the-tool). Optional |

The work of `build` is three actions: take the source (`tp.source()`), pass it through the steps (`offset`, `contours`, `order`) and hand over the paths (`tp.cut`, `tp.cutEach`).

## Values

The steps work with two kinds of values.

- [**Region**](region.md) — closed areas with holes and islands. This is what is selected on the canvas (`tp.source()`) and everything made from it by offsets and boolean operations.
- [**Lines**](lines.md) — paths: closed loops and open lines. Arcs are kept as arcs.

Every step is a method of a value, and each call returns a new value without touching the original one. So the steps are written as a chain, from left to right in the order they run:

```js
var paths = tp.source().offset(tp.tool.diameter).contours().order();
//          Region      → Region                → Lines     → Lines
```

The tool and the job are not written in the steps: `region.loops(…)` or `lines.order()` already know the tool and the side of the calculation.

The [`geo`](geo.md) object builds regions and lines of your own — for example, to subtract a clamp:

```js
var safe = tp.source().subtract(geo.circle(30, 0, 12));
```

## Raw data

When there is no ready step, you edit the path yourself. A path is a [Path](path.md) object: `{ closed, points }`, where `points` are the vertices `{ x, y, bulge }` in millimeters.

```js
var loops = pocket.loops(-step)
    .map(function (path) {                  // path → path, array of paths or null (drop)
        if (path.length < 1.0) return null;
        path.points.forEach(function (v) { v.y += 0.02 * Math.sin(v.x); });
        return path;
    })
    .filter(function (path) { return path.closed; })
    .sortBy(function (path) { return path.bounds.left; });
```

A whole value turns into a plain array and back: `lines.toArray()` and [`geo.lines(array)`](geo.md), `region.toArray()` and [`geo.region(array)`](geo.md#regiondata).

## Result

The paths are handed over with the functions of [`tp`](tp.md#result): `tp.cut(lines)` makes one plunge group of all the lines, `tp.cutEach(lines)` makes a group of every line. `tp.area(region)` tells what is cleared.

The second parameter of `tp.cut` and `tp.cutEach`, `depth`, is optional: the depth of this group instead of the one in the form, see [Depth as a surface](#depth-as-a-surface). Without it the group goes to the depth from the form.

The output strategy is one of the ready strategies of the text:

| `tp.strategy` | How the groups are cut |
|---|---|
| `"profile"` | A closed line is cut with a spiral ramp or with a plunge on every depth pass, an open one goes back and forth. The default |
| `"pocket"` | The lines of one group are linked at depth where the link cuts nothing extra (inside `tp.area`) |
| `"raster"` | Every line is a pass of its own at every depth |

A laser needs no strategy: it passes every line once.

A script that has handed over no group creates no toolpath.

## Finishing pass

A script that names `"finish"` in `uses` gets the [**Finishing pass**](help:gcode/form.md#finishing-pass) group in the form and its allowance, in millimetres, in `tp.allowance`. If the check box is cleared, it is zero. Roughing stays away from the wall by the allowance, and `tp.finish` takes the lines of the wall itself. This is how `outline.js` works:

```js
var uses = ["direction", "finish"];

function build(p, tp) {
    var part = tp.source().solid();
    var d = tp.tool.diameter;
    tp.cutEach(part.offset(d + 2 * tp.allowance).contours().order());
    if (tp.allowance > 0) tp.finish(part.offset(d).contours().order());
    tp.strategy = "profile";
}
```

The finishing pass goes after all the groups, at the depth from the form. The program adds the lead to the wall and the lead away from it by itself.

## Depth as a surface

The depth in the form is one number. The second argument of `tp.cut` and `tp.cutEach` gives a group a depth of its own — positive, in millimeters down from the surface. This way you cut not a step but a surface: the depth changes from point to point, and the cutter follows it by its level lines.

The built-in script `chamfer.js` cuts a chamfer this way. A chamfer is given by its width and angle, and the depth from the form is, for this script, the level of the surface the edge lies in. The surface of a chamfer: at the width from the edge it is at that level, and at the very edge it is lower by the height of the chamfer. The script writes it as level lines — where the wall of the part stands at a given depth, counted from the surface of the edge:

```js
function heightOf(p) {                              // how far down the chamfer goes
    return p.shape == "round" ? p.width : p.width * Math.tan(p.angle * Math.PI / 180);
}

function wallAt(depth, height, p) {
    if (p.shape == "round") {                       // a quarter of a circle, radius = width = height
        var up = height - depth;
        return height - Math.sqrt(height * height - up * up);
    }
    return (height - depth) / Math.tan(p.angle * Math.PI / 180);   // a plane
}
```

Next you have to find where the axis of the tool stands at each level, so that the tool touches the surface and never goes below it. The tool is not a point: an end mill touches with the corner of its bottom, the cone of an engraver — with its side. `tp.tool.diameterAt(t)` gives the diameter of the tool at the height `t` above the tip, and the script probes the tool by height:

```js
function axisAt(z, height, p, tp) {                 // z: the tip below the surface of the edge
    var axis = Infinity;
    for (var k = 0; k <= probes; ++k) {
        var t = z * k / probes;                     // height above the tip
        axis = Math.min(axis, wallAt(z - t, height, p) - tp.tool.diameterAt(t) / 2);
    }
    return axis;                                    // from the edge into the part
}
```

And the calculation itself — a lap per level, each at its own depth:

```js
function build(p, tp) {
    var top = tp.depth;                             // the surface the edge lies in
    var height = heightOf(p);
    var count = Math.max(1, Math.ceil(height / p.step - 1e-9));
    var into = tp.side == "outer" ? -1 : 1;         // outside: going into the part shrinks the region
    var source = tp.source();
    for (var i = 1; i <= count; ++i) {
        var z = height * i / count;
        var lap = source.offset(into * 2 * axisAt(z, height, p, tp)).contours().order();
        tp.cutEach(lap, top + z);                   // a lap at its own depth
    }
    tp.strategy = "profile";
}
```

Replace the body of `wallAt` with any falling function — the same laps will cut another edge.

What you should know about depths of their own:

- A group deeper than the **Pass (Ap)** of the tool is cut in several passes, as usual.
- Groups without a depth of their own go to the depth from the form — the two can be mixed.
- `tp.setPasses(groups, depths)` takes the depths as the second argument, one for every group. Without it all the groups are at the depth from the form again.
- `tp.tool.diameter` is calculated for the depth from the form. For another depth use `tp.tool.diameterAt(depth)`.

## View on the canvas

By default the toolpath looks like a built-in operation with the same strategy. A view of your own is a list of bricks — the built-in views are made of the same ones:

| Brick | What it draws |
|---|---|
| `area` | The fill of the `tp.area()` area |
| `areaTrace` | The same with an outline of the tool diameter; no area — the trace of the paths |
| `trace` | The trace: the paths drawn with a pen of the tool diameter |
| `paths` | The path lines, a group is one item |
| `pathsEach` | The same, but every line is selected by itself |
| `links` | Moves at depth between the lines of one group |
| `rapids` | Rapid moves between the groups |
| `rapidsAll` | Rapid moves between all lines |

```js
tp.view = ["area", "trace", "paths", "rapids"];
```

The bricks are drawn in the order they are listed: first the underlay (`area`, `trace`), then the paths, the rapid moves on top. The view is stored in the toolpath: when a project is opened, it is restored without running the script.

## Options

`options` is the list of options; the fields and groups are described on the [Option](option.md) page. A value comes as `p.<name>`, whatever group the option is in.

```js
var options = [
    { name: "walls", type: "choice", values: ["off", "first", "last"], default: "last",
      label: { en: "Pass along the walls", ru: "Обход по контуру" } },
];
```

## Options fitted to the tool

Some options depend on the tool: the angle of a chamfer cut by an engraver is set by the angle of its cone. To spare the user typing them, the script declares the function `adjust(p, tool)`. The form calls it when another tool is chosen and puts the values it returns into the tree:

```js
function adjust(p, tool) {
    var cone = tool.type == "engraver" && tool.angle > 0 && tool.angle < 180;
    if (!cone) return { step: 0.1 };                // an end mill: fine steps
    return {
        shape: "chamfer",
        angle: 90 - tool.angle / 2,                 // the side of the cone is the chamfer
        step: tool.length > 0 ? tool.length : 100,  // a lap per length of the cutting edge
    };
}
```

- `p` holds the current values of the options. `tool` is the tool from the database, its fields are on the [Tool](tool.md) page. There is no depth here yet, so `tool.diameter` is the diameter of the tool and not the one at the depth, unlike `tp.tool.diameter`.
- The function returns an object “option name — value”. Options that are not in it are left alone; the function may return nothing. A number outside the limits of the option is brought to the nearest limit.
- When the tool is changed, all the returned values are put in. When the form is opened or a script is chosen — only into the options that stand at their defaults: what you entered yourself stays.
- When a finished toolpath is edited, the function is not called: the values come from the toolpath.
- In the command line the function is called in the same way; the options named in the command take precedence.

## Errors and debugging

- An error while the file is read — a syntax error or an error in the description of the options — is shown in the form as a red line as soon as the file is saved: the file name, the line number, the text.
- An error during the calculation — an exception, a wrong argument of a step, `tp.error(...)` — stops the calculation; the message with the file name and the line is shown in a window. A script is never skipped silently.
- A script that takes more than three seconds to read is considered hung, and the form shows an error: when the file is read, it only declares options and functions and has nothing to calculate at the top level. The calculation has no time limit, but the **Cancel** button interrupts it too.
- You can stop the script at a line, look at the variables and go step by step in the [script editor](editor.md#debugging).
- `console.log(...)` writes to the log of the program. You can see it in the window of the editor when debugging is on, and in the terminal the program was started from; when working [without a window](help:ggeasy/cli.md#script-commands) — with the `--verbose` option.

A script is also easy to check from the command line: edit the file, run the `toolpath` command, look at the toolpath text — without a single click.

## See also

- [Tp](tp.md), [Region](region.md), [Lines](lines.md), [Geo](geo.md): everything a toolpath script can use.
- [Example: clearing around the part](examples.md#toolpath-script-clearing-around-the-part).
- [Hook scripts](hooks.md) — the same values and steps, but inside a built-in operation.
- [G-code generation](generate.md) — how the G-code text is made from the paths.
