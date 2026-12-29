# Hook scripts

A hook script changes the data *inside* a built-in toolpath calculation without
touching the program. The calculation of every toolpath is a chain of steps
(offset -> contours -> order -> ...), and the chain has named points. If the file
`scripts/hooks/<toolpath>.js` defines a function with the name of a point, the
value passes through that function:

```js
// scripts/hooks/pocketoffset.js
function loops(lines, p, tp) {       // gets the value of the point, returns the changed one
    return lines.filter(function (path) { return path.length > tp.tool.diameter; });
}
```

No file, or no function for a point -- the value goes on as it is, and the
programs are exactly the same as without hooks. This folder ships empty: the
files in `examples/` do nothing until they are copied one level up.

The file name is the name of the toolpath script next to it in `scripts/`:
`profile.js`, `pocketoffset.js`, `pocketraster.js`, `crosshatch.js`, `thermal.js`,
`voronoi.js`, `drilling.js` (holes milled from the drilling form).

When the file is there, the form of the toolpath shows the line
*Hook script: <file>* and the options the file declares. An error in the script
stops the calculation with the message of the script -- a hook is never skipped
silently. `Cancel` interrupts a hook as well.

## Points

| Toolpath | Points |
|---|---|
| every one | `source` -- the selected closed contours before anything is computed (region); `passes` -- the finished plunge groups (array of lines) |
| Profile, holes milled as a profile | `contours` -- before ordering; `open` -- open lines; `corners` -- contours in the order and direction of travel, both roughing and finishing: the place for dog-bones |
| Pocket, holes milled as a pocket | `area` -- the region to clear (region); `loops` -- the loops before they are stacked into plunges |
| Raster, Crosshatch | `area` (region); `rows` -- the strokes before they are welded; `walls` -- the pass along the walls |
| Thermal | `contours`, `spokes` |
| Voronoi | `skeleton` -- the lines before the offset; `loops` |

A function gets `(value, p, tp)`: the value of the point, the values of the
options of the script and the context object. It returns the new value; returning
nothing keeps the value (possibly changed in place by `lines.add`).

## Values

There are two kinds of values: a **region** (closed, exact, with holes) and
**lines** (loops and open lines, arcs are kept as arcs). Every step of the core
is a method, and each call returns a new value:

| Region | |
|---|---|
| `offset(delta)` | where the tool centre may go; `delta` is the FULL width, the sign is the direction |
| `unite(r)` / `union(r)`, `subtract(r)`, `intersect(r)` | booleans |
| `solid()`, `removeSmall(minFeature)` | no holes; no tiny pieces |
| `bodies()`, `cutouts(margin, frame)`, `pocketBodies(side)` | array of regions |
| `fillArea(forbidden, minFeature)` | the area for the tool centre |
| `contours()` | the boundary as lines |
| `loops(step, limit, base)`, `innerLoops(limit)` | concentric loops |
| `zigzag(step, angle)` | strokes with a pass along the walls |
| `outline()` | `{ loops, swept, keepOut }` |

| Lines | |
|---|---|
| `offset(delta)` | a stroke around the lines (region) |
| `clip(region, "difference" \| "intersection")` | cut by a region |
| `order("byDepth" \| "byBranch")` | order and direction of profile contours |
| `nearest(point)`, `merge(glue, loops)`, `reversed(on)` / `reverse()`, `direction()` | route |
| `trimEnds()`, `dogBones(convent)`, `solidLines()` | |
| `stack()`, `each()` | plunge groups (array of lines) |
| `swept()` | the strip removed along the lines (region) |

The tool and the job are never written: `region.offset(d)` already knows the tool
of the calculation. The same steps are free functions of `tp`:
`tp.join([a, b])`, `tp.nearest(groups, tp.start)`.

`tp` also has: `tp.tool` (`name`, `type`, `diameter` at the depth, `stepOver`,
`angle`, `passDepth`, `length`, `diameterAt(height)` -- the diameter at a height above the tip),
`tp.depth`, `tp.side` (`"on"`, `"outer"`, `"inner"`), `tp.convent`,
`tp.direction`, `tp.materialLeft` (the part is on the left of travel -- for
contours after `order`), `tp.start`, `tp.glue`, `tp.weld`, `tp.source()`,
`tp.open()`, `tp.lines(array)`, `tp.region(array)`, `tp.error(text)`,
`tp.message(text)`, `tp.bulge(x1, y1, x2, y2, cx, cy, ccw)`, `tp.polar(r, deg)`.

## Raw data

A path is `{ closed, points: [{ x, y, bulge }] }`; `bulge` is the bulge of the
segment that STARTS at the vertex (0 -- a straight one, `tan(angle / 4)` for an
arc, positive is counter-clockwise). A path also has `length`, `area` and
`bounds` (`left`, `right`, `top`, `bottom`, `width`, `height`).

```js
var loops = pocket.loops(-step)
    .map(function (path) {                 // path -> path | array of paths | null (drop)
        if (path.length < 1.0) return null;
        path.points.forEach(function (v) { v.y += 0.02 * Math.sin(v.x); });
        return path;
    })
    .filter(function (path) { return path.closed; })
    .sortBy(function (path) { return path.bounds.left; });
```

`lines.toArray()` gives a plain array of paths, `tp.lines(array)` makes lines of
it again; `region.toArray()` gives `[{ outer, holes }]`, and `tp.region(array)`
builds a region the same way the selection is built (gaps are welded, nesting is
even-odd). `lines.flatten(tolerance)` turns arcs into chords, `lines.add(other)`
appends in place, `lines.count`, `lines.length`, `lines.bounds`, `region.area`.

## Options

```js
var options = [
    { name: "minAngle", type: "number", min: 10, max: 170, step: 5, decimals: 0, default: 60,
      label: { en: "Corners from, °", ru: "Углы от, °" } },
    { group: { en: "More", ru: "Ещё" }, options: [ /* ... */ ] },
];
```

The format is the one of the postprocessors (`scripts/posts/README.md`): `bool`,
`number`, `choice`, `text`, groups to any depth. The values come as the second
argument, `p.minAngle`. They are remembered by the form and stored in the
toolpath, so editing a toolpath brings them back.

## Command line

Toolpath commands apply the hook of their toolpath too. `hooks=no` switches it
off; `hook-<option>=<value>` sets an option of the script, its name written with
dashes: `hook-min-angle=45`.
