# Toolpath scripts

A file in this folder is a toolpath of its own: the *Scripted* form lists the
`*.js` files here, shows the options a script declares and runs its `build()`.
The script builds the paths with the same steps the built-in toolpaths are made
of and names a ready output strategy -- it does not write G-code itself.

```js
var uses = ["direction"];            // common fields of the form the script needs: "side", "direction", "finish"

var options = [                      // the format of scripts/posts/README.md
    { name: "passes", type: "number", min: 1, max: 20, decimals: 0, default: 2,
      label: { en: "Passes", ru: "Проходы" } },
];

function build(p, tp) {
    var copper = tp.source();                         // the selected closed contours, a region
    for (var i = 0; i < p.passes; ++i)
        tp.cutEach(copper.offset(tp.tool.diameter * (1 + i * 0.8)).contours().order());
    tp.strategy = "profile";
}
```

An optional `adjust(p, tool)` fits the options to the tool: the form calls it when
another tool is picked and puts the values it returns into the options (`tool` has
`name`, `type`, `diameter`, `angle`, `length`, `passDepth`, `stepOver`). `chamfer.js`
takes the angle of the chamfer from the angle of a V-bit this way.

`p` holds the values of the options, `tp` is the context. The values -- regions
and lines -- with all their steps and the raw data (`map`, `toArray`,
`tp.lines(array)`) are described in `scripts/hooks/README.md`: hook scripts and
toolpath scripts share them.

## Result

| | |
|---|---|
| `tp.cut(lines, depth)` | one plunge group: the tool goes down once and passes all these lines. `depth` is optional: the depth of this group instead of the one in the form |
| `tp.cutEach(lines, depth)` | every line is a group of its own |
| `tp.finish(lines)` | one more lap along these lines after all the groups, at the depth of the form, with a lead to the wall. The script asks for it with `"finish"` in `uses` and leaves `tp.allowance` on the wall (0 -- no finishing pass); see `outline.js` |
| `tp.passes()`, `tp.setPasses(groups, depths)` | the groups made so far; replace them (`lines.stack()` gives groups). `depths` is optional: a depth for every group |
| `tp.area(region)` | what is cleared: filled on the scene, and the pocket strategy links loops at depth only inside it |
| `tp.strategy` | `"profile"` (default), `"pocket"`, `"raster"`; a laser tool always burns every line once |
| `tp.view` | how the toolpath looks on the scene, see below; by default it follows the strategy |
| `tp.error(text)` | stop with a message |

The strategies are the shared ones of `scripts/common_gcode.js`:

- `profile` -- a closed line is a spiral ramp or a plunge per level, an open one goes
  back and forth;
- `pocket` -- loops of one group are linked at depth where the link cuts nothing
  extra;
- `raster` -- every line is a pass of its own at every depth.

## Depth as a surface

The depth in the form is one number. A script may give every group a depth of its
own -- positive, in millimetres down from the surface -- and so cut a surface by
its level lines:

```js
for (var i = 1; i <= count; ++i) {
    var z = tp.depth * i / count;
    tp.cutEach(source.offset(-2 * insetAt(z)).contours().order(), z);
}
```

A group deeper than the pass depth of the tool is cut in several passes, as
usual. `tp.tool.diameterAt(height)` gives the diameter of the tool at a height
above its tip -- the cone of a V-bit -- to find where the tool touches the
surface. `chamfer.js` is the example: a chamfer or a rounded edge with any mill.

## View

`tp.view` is a list of bricks -- the built-in views are made of the same ones:

| Brick | |
|---|---|
| `area` | fill of `tp.area()` |
| `areaTrace` | the same with an outline of the tool diameter; no area -- the trace of the paths |
| `trace` | the cut: the paths drawn with a pen of the tool diameter |
| `paths` | the path lines, a group is one item |
| `pathsEach` | the same, every line is selected by itself |
| `links` | moves at depth between the lines of a group |
| `rapids` | rapid moves between the groups |
| `rapidsAll` | rapid moves between all lines |

```js
tp.view = ["area", "trace", "paths", "rapids"];
```

The bricks are drawn in the listed order: first the underlay (`area`, `trace`),
then the paths group by group, the rapids on top.

## Command line

```
toolpath script=isolation tool="V 30" depth=0.1 passes=3 overlap=30
```

`script` is the file name with or without `.js`; the options of the script are
written with dashes (`stepOver` -> `step-over`). `GGEasy --help toolpath` lists
the common parameters.
