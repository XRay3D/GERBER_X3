# Writing a script

A toolpath script is a `*.js` file in `toolpaths` in the [scripts folder](help:gcode/scripts.md#where-they-are). The [Scripted](index.md) form shows it in the list, builds the tree of options from its description and runs it during the calculation. You do not need to restart GGEasy: the form itself notices a new or changed file. It is convenient to write in the [script editor](help:gcode/editor.md): it suggests the steps and the options.

The script does not write G-code. It builds the paths — where the center of the tool goes — and names a ready output strategy: profile, pocket or raster. The text is made from the paths by the same [generation scripts](help:gcode/scripts.md) and [postprocessor](help:gcode/posts.md) as for the built-in operations.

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

- A **region** — closed areas with holes and islands. This is what is selected on the canvas (`tp.source()`) and everything made from it by offsets and boolean operations.
- **Lines** — paths: closed loops and open lines. Arcs are kept as arcs.

Every step is a method of a value, and each call returns a new value without touching the original one. So the steps are written as a chain, from left to right in the order they run:

```js
var paths = tp.source().offset(tp.tool.diameter).contours().order();
//          region      → region                → lines     → lines
```

The tool and the job are not written in the steps: `region.offset(d)` already knows the tool of the calculation.

### Region steps

<!-- script-api: Region -->
| Step | What it gives |
|---|---|
| `offset(delta)` | The region grown (`delta > 0`) or shrunk (`delta < 0`). `delta` is the **full width**: the boundary moves by half of it. `offset(d)` with the cutter diameter is where the center of a cutter that touches the edge goes |
| `unite(r)`, `union(r)` | Union with another region: two names of one step |
| `subtract(r)` | Difference: without another region |
| `intersect(r)` | Intersection with another region |
| `solid()` | The silhouette: the same bodies without holes |
| `removeSmall(size)` | No tiny pieces: those smaller than a circle of radius `size` are removed |
| `bodies()` | An array of regions — the bodies one by one |
| `cutouts(margin, frame)` | An array of regions — the cutouts: what is left of the bounding frame with the margin `margin` after the region is subtracted. The margin between the frame and the part is not counted as a cutout; `frame = true` keeps it too |
| `pocketBodies(side)` | An array of regions — what a pocket clears from the side `side`: inside — the bodies themselves, outside — everything they do not occupy |
| `contours()` | The boundary of the region as lines |
| `loops(step, limit, base)` | Concentric loops with the step `step` between them: `step < 0` — inwards while there is room, `step > 0` — outwards, `limit` of them. `base` is the offset of the first loop (full width) |
| `innerLoops(limit)` | Loops inwards from the wall, the first one at the cutter radius from it, the step is taken from the tool. `limit` — at most that many, 0 — to the end |
| `zigzag(step, angle)` | A zigzag: strokes with the step `step` at the angle `angle` (degrees, clockwise), joined along the walls |
| `outline()` | A pass around the part on the outside, at the radius from the silhouette: an object `{ loops, swept, keepOut }` — the loops, the strip they remove, and the area that must not be entered afterwards |
| `fillArea(forbidden, minFeature)` | The area for the tool center: the bodies shrunk by the radius, without the region `forbidden` and pieces smaller than `minFeature`. For an array of regions — `tp.fillArea(bodies, …)` |

### Line steps

<!-- script-api: Lines -->
| Step | What it gives |
|---|---|
| `offset(delta)` | A region — a strip of width `delta` around the lines |
| `swept()` | A region — the strip the tool removes along the lines |
| `clip(region, type)` | The lines cut by a region: `"difference"` — what is outside it, `"intersection"` — what is inside |
| `order(mode)` | Profile contours in the order of travel (from the inside out), turned by the side and the direction from the form. `mode` is `"byDepth"` (default) or `"byBranch"` |
| `nearest(point)` | From nearest to nearest, starting from the point `point` — usually `tp.start` |
| `merge(glue, loops)` | Joins the lines whose ends are no farther apart than `glue`; `loops = true` closes those that have met |
| `reversed(on)` | Reverses all the lines; `on = false` — as they are |
| `reverse()` | The same as `reversed(true)` |
| `direction()` | Reverses by the direction from the form: conventional — reversed |
| `trimEnds()` | Open lines shortened by the radius at each end; those shorter than the diameter are removed |
| `dogBones(convent)` | Dives along the bisector in inner right angles — the built-in corner trimming of the profile |
| `stack()` | An array of lines — the loops by plunge groups: nested loops no farther apart than the diameter go as one chain from the inside out |
| `each()` | An array of lines — every line by itself |
| `solidLines()` | Without lines of fewer than two vertices |

The same steps are free functions of `tp` too: `tp.offset(region, d)`. This is how you call the steps that take an array of regions: `tp.join(bodies)`, `tp.fillArea(bodies, forbidden, minFeature)`.

### Properties and your own functions

<!-- script-api: Lines, region: Region -->
| | |
|---|---|
| `lines.count` | The number of lines |
| `lines.length` | The total length, mm |
| `lines.bounds` | The bounding box of all the lines |
| `lines.empty` | There are no lines |
| `region.count` | The number of bodies |
| `region.area` | The area, mm² |
| `region.bounds` | The bounding box of the region |
| `region.empty` | The region is empty |
| `lines.add(other)` | Appends lines to the end — in place, without a new value |
| `lines.flatten(tolerance)` | Arcs as chords with a deviation of at most `tolerance` |
| `lines.map(fn)` | Every path through your own function: path → path, an array of paths or `null` (drop it), see [below](#raw-data) |
| `lines.filter(fn)` | Only the paths for which the function returned `true` |
| `lines.sortBy(fn)` | In ascending order of the number the function returned for the path |
| `lines.forEach(fn)` | Calls the function for every path; the lines do not change |

## Raw data

When there is no ready step, you edit the path yourself. A path is an object `{ closed, points }`, where `points` are the vertices `{ x, y, bulge }` in millimeters. `bulge` is the bulge of the segment that **starts** at this vertex: 0 — a straight one, otherwise an arc, `tan(angle / 4)`, positive is counterclockwise. A path also has `length`, `area` and `bounds` (`left`, `right`, `top`, `bottom`, `width`, `height`).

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

A whole value turns into a plain array and back:

<!-- script-api: Lines, tp: Tp, region: Region -->
| | |
|---|---|
| `lines.toArray()` | An array of paths |
| `tp.lines(array)` | Lines from an array of paths; `tp.lines()` — empty lines |
| `region.toArray()` | An array of `{ outer, holes }`: the outer path and the paths of the holes |
| `tp.region(array)` | A region from such an array or from an array of paths. It is built the same way as the selection: tiny gaps are welded, nesting is even-odd |

The fields of the objects your function works with:

<!-- script-api: Path, point: Point, body: Body, outline: Outline -->
| | |
|---|---|
| `path.points` | The vertices of the path in order |
| `path.closed` | The path is closed: a segment goes from the last vertex to the first |
| `path.length` | The length of the path, mm |
| `path.area` | The area inside the path, mm²; above zero — counterclockwise |
| `path.bounds` | The bounding box of the path |
| `point.bulge` | The bulge of the segment that starts at the vertex: 0 — a straight segment, above zero — a counterclockwise arc |
| `body.outer` | The outer path of a body from `region.toArray()` |
| `body.holes` | The paths of the holes of the body |
| `outline.loops` | The loops around the part from `region.outline()` |
| `outline.swept` | The strip these loops remove |
| `outline.keepOut` | Where the tool must not go afterwards |

Arcs are easier to calculate with the ready functions:

<!-- script-api: Tp -->
| | |
|---|---|
| `tp.bulge(x1, y1, x2, y2, cx, cy, ccw)` | The bulge of an arc from point to point around a center; `ccw` — counterclockwise |
| `tp.polar(radius, deg)` | A point on a circle around (0, 0) |
| `tp.deg2rad(deg)` | Degrees to radians |
| `tp.rad2deg(rad)` | Radians to degrees |

## Result

<!-- script-api: Tp -->
| | |
|---|---|
| `tp.cut(lines, depth)` | One plunge group: the tool goes down once and passes all these lines |
| `tp.cutEach(lines, depth)` | Every line is a group of its own |
| `tp.finish(lines)` | The finishing pass along these lines, see [below](#finishing-pass) |
| `tp.passes()` | The groups handed over so far, as an array of lines |
| `tp.setPasses(groups, depths)` | Replace the groups: `groups` is an array of lines, for example from `lines.stack()` |
| `tp.area(region)` | What is cleared: the area is filled on the canvas, and the “pocket” output strategy links loops at depth only inside it |
| `tp.strategy` | The output strategy, see below |
| `tp.view` | [View on the canvas](#view-on-the-canvas) |
| `tp.error(text)` | Stop the calculation with this message |
| `tp.message(text)` | The label of the calculation progress |
| `tp.progress(value, max)` | The progress bar of the calculation: `value` of `max` is done |

`depth` is optional: the depth of this group instead of the one in the form, see [Depth as a surface](#depth-as-a-surface). Without it the group goes to the depth from the form.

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

## What tp has

<!-- script-api: Tp, tp.tool: TpTool -->
| | |
|---|---|
| `tp.source()` | The selected closed contours — a region |
| `tp.open()` | The selected open lines |
| `tp.tool.diameter` | The diameter of the tool at the depth from the form (for an engraver — the diameter of the cone at this depth, for a laser — the width of the trace) |
| `tp.tool.diameterAt(t)` | The diameter at the height `t` above the tip |
| `tp.tool.stepOver` | The stepover of the tool, mm |
| `tp.tool.passDepth` | The pass depth of the tool, mm |
| `tp.tool.angle` | The angle of the engraver cone or of the drill tip, degrees |
| `tp.tool.length` | The length of the cutting edge, mm |
| `tp.tool.name` | The name of the tool |
| `tp.tool.type` | The kind of the tool: `"drill"`, `"endMill"`, `"engraver"`, `"laser"`, `"threadMill"` |
| `tp.tool.index` | Which of the chosen tools it is, from zero |
| `tp.join(bodies)` | An array of regions merged back into one region |
| `tp.toolCount` | How many tools are chosen |
| `tp.tool` | The tool of the calculation |
| `tp.toolDiameter` | The same as `tp.tool.diameter` |
| `tp.laser` | The tool is a laser |
| `tp.depth` | The depth from the form, mm |
| `tp.side` | The side from the form: `"outer"`, `"inner"`, `"on"` |
| `tp.direction` | The direction from the form: `"climb"` or `"conventional"` |
| `tp.convent` | The direction from the form is conventional |
| `tp.allowance` | The allowance of the finishing pass from the form, mm; 0 — no finishing pass |
| `tp.materialLeft` | For contours after `order()`: the part is on the left of travel |
| `tp.start` | The point from which “nearest” is counted: the tool comes there before the program |
| `tp.weld` | The tolerance for welding the ends of strokes, mm: ends closer than this count as one point |
| `tp.glue` | The glue of the project, mm: ends of lines this close are joined |

## Options

`options` is a list in the same format as for the postprocessors: `bool`, `number`, `choice`, `text`, labels and tooltips by language, groups to any depth. The fields are described in [Options of your own post](help:gcode/posts.md#options-of-your-own-post).

```js
var options = [
    { name: "walls", type: "choice", values: ["off", "first", "last"], default: "last",
      label: { en: "Pass along the walls", ru: "Обход по контуру" } },
    { group: { en: "More", ru: "Ещё" }, options: [
        { name: "angle", type: "number", min: -180, max: 180, step: 5, decimals: 1, default: 45,
          label: { en: "Angle, °", ru: "Угол, °" },
          tip: { en: "Clockwise from the X axis.", ru: "По часовой от оси X." } },
    ] },
];
```

The value comes as `p.<name>`, whatever group the option is in. In the [command line](index.md#from-the-command-line) the name is written with dashes: `stepOver` — `step-over`.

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

- `p` holds the current values of the options. `tool` is the tool from the database, its fields are in the table below. There is no depth here yet, so `tool.diameter` is the diameter of the tool and not the one at the depth, unlike `tp.tool.diameter`.
- The function returns an object “option name — value”. Options that are not in it are left alone; the function may return nothing. A number outside the limits of the option is brought to the nearest limit.
- When the tool is changed, all the returned values are put in. When the form is opened or a script is chosen — only into the options that stand at their defaults: what you entered yourself stays.
- When a finished toolpath is edited, the function is not called: the values come from the toolpath.
- In the command line the function is called in the same way; the options named in the command take precedence.

<!-- script-api: Tool -->
| | |
|---|---|
| `tool.name` | The name of the tool |
| `tool.type` | The kind: `"drill"`, `"endMill"`, `"engraver"`, `"laser"`, `"threadMill"` |
| `tool.diameter` | The diameter of the tool, mm |
| `tool.angle` | The angle of the engraver cone or of the drill tip, degrees |
| `tool.length` | The length of the cutting edge, mm |
| `tool.passDepth` | The pass depth, mm |
| `tool.stepOver` | The stepover, mm |

## Errors and debugging

- An error while the file is read — a syntax error or an error in the description of the options — is shown in the form as a red line as soon as the file is saved: the file name, the line number, the text.
- An error during the calculation — an exception, a wrong argument of a step, `tp.error(...)` — stops the calculation; the message with the file name and the line is shown in a window. A script is never skipped silently.
- A script that takes more than three seconds to read is considered hung, and the form shows an error: when the file is read, it only declares options and functions and has nothing to calculate at the top level. The calculation has no time limit, but the **Cancel** button interrupts it too.
- You can stop the script at a line, look at the variables and go step by step in the [script editor](help:gcode/editor.md#debugging).
- `console.log(...)` writes to the log of the program. You can see it in the window of the editor when debugging is on, and in the terminal the program was started from; when working [without a window](help:ggeasy/cli.md#script-commands) — with the `--verbose` option.

A script is also easy to check from the command line: edit the file, run the `toolpath` command, look at the toolpath text — without a single click.

## See also

- [Hook scripts](help:gcode/hooks.md) — the same values and steps, but inside a built-in operation: correct the loops of a pocket or the corners of a profile without rewriting the whole operation.
- [Generation scripts](help:gcode/scripts.md) — how the G-code text is made from the paths.
- [Script](help:shscript/index.md) — shapes built by a program.
