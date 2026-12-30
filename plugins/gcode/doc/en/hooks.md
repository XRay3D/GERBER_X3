# Hook scripts
<!-- help-widget: Profile::Form/hookBox PocketOffset::Form/hookBox PocketRaster::Form/hookBox Drilling::Form/hookBox Thermal::Form/hookBox CrossHatch::Form/hookBox Voronoi::Form/hookBox -->

A hook script is a JavaScript file that changes the data **inside** the calculation of a built-in operation without touching the program itself. The calculation of every operation is a chain of steps: offset → contours → order of travel → … The chain has named points. If the hook script has a function with the name of a point, the value passes through that function:

```js
// scripts/hooks/pocketoffset.js
function loops(lines, p, tp) {          // gets the value of the point, returns the changed one
    return lines.filter(function (path) { return path.length > tp.tool.diameter; });
}
```

This hook script drops the pocket loops that are shorter than the cutter diameter.

A hook script is for the case when a built-in operation does almost what you need. If you need an operation that does not exist at all, write a [toolpath script](help:gctoolpath/scripting.md): hook scripts and toolpath scripts share the values, the steps and the work with raw data, and all of that is described there.

## Where they are

The hook scripts are in `hooks` in the [scripts folder](scripts.md#where-they-are). The file name is the name of the [generation script](scripts.md) of the same operation:

| File | Operation |
|---|---|
| `profile.js` | Profile |
| `pocketoffset.js` | Pocket |
| `pocketraster.js` | Raster pocket |
| `crosshatch.js` | Crosshatch |
| `thermal.js` | Thermal relief |
| `voronoi.js` | Voronoi diagram |
| `drilling.js` | Drilling — holes milled as a pocket and as a profile |

The folder ships empty: it holds only `README.md` and the `examples` folder with examples. An example starts to work when it is copied one level up, into `scripts/hooks` itself.

No file, or no function for a point — the value goes on as it is, and the toolpaths are exactly the same as without hook scripts.

## In the operation form
<!-- help-widget: Profile::Form/lblHook Profile::Form/pbHookEdit Profile::Form/pbHookFolder Profile::Form/hookOptions -->

When the hook script file is there, the operation form shows the line **Hook script: \<file>** below its fields, and below the line — the tree of the options the hook script declares. The form watches the folder: the line appears and disappears together with the file, and the options are updated when the file is saved.

| Item | What it does |
|---|---|
| **Hook script: \<file>** | The hook script of this operation is found and will be applied. The tooltip lists its functions, that is, the points it takes |
| Red line | An error in the hook script: the file name, the line number and the text |
| **Edit the hook script** (button) | Opens the hook in the [script editor](editor.md) |
| **Open the folder of hook scripts** (button) | Opens `scripts/hooks` in the file manager |
| Tree of options | Works the same way as the [postprocessor options](posts.md#postprocessor-options) |

The form remembers the values of the options between runs. A toolpath stores the name of the hook script and the values it was calculated with; when you edit a finished toolpath, they return to the tree.

An error in a hook script stops the calculation with the message of the script: a hook script is never skipped silently. The **Cancel** button interrupts a hook script as well.

## Points

| Operation | Points |
|---|---|
| Any | `source` — the selected closed contours before the calculation (region); `passes` — the finished plunge groups (array of lines) |
| Profile; holes milled as a profile | `contours` — the contours before ordering; `open` — open lines; `corners` — contours in the order and direction of travel, both roughing and finishing: the place for dog-bones in the corners |
| Pocket; holes milled as a pocket | `area` — the area to fill (region); `loops` — the loops before they are stacked into plunge groups |
| Raster pocket, crosshatch | `area` (region); `rows` — the strokes before they are welded; `walls` — the pass along the walls |
| Thermal relief | `contours`, `spokes` |
| Voronoi diagram | `skeleton` — the lines before the offset; `loops` |

A function gets `(value, p, tp)`: the value of the point, the values of its own options and the context — the same `tp` that a [toolpath script](help:gctoolpath/scripting.md#what-tp-has) has. It returns the new value. If it returns nothing, the value stays — possibly changed in place through `lines.add`.

The value of a point is a region or lines with all their steps: `lines.clip(region)`, `lines.map(...)`, `region.offset(d)`. You can return a plain array of paths too.

## Options

A hook script declares its own options with the `options` list — in the same format as a [toolpath script](help:gctoolpath/scripting.md#options) and a [postprocessor](posts.md#options-of-your-own-post):

```js
var options = [
    { name: "minLength", type: "number", min: 0, max: 100, step: 0.1, decimals: 2, default: 1,
      label: { en: "Loops from, mm", ru: "Витки от, мм" } },
];

function loops(lines, p, tp) {
    return lines.filter(function (path) { return path.length >= p.minLength; });
}
```

## Example: dog-bones in profile corners

A cutter cannot cut a sharp inner corner: a fillet of its radius is left there, and a part with a right angle does not fit into such a slot. So the corner is “trimmed” — the cutter dives into it a little farther. The built-in **Corner Trimming** checkbox of the [profile](help:gcprofile/index.md) does this only in right angles and only along the bisector. The hook script `scripts/hooks/examples/profile.js` does the same at the `corners` point, but gives you a choice.

To make it work, copy the file to `scripts/hooks/profile.js` and clear the built-in checkbox in the profile form. The options appear in the form:

| Option | What it sets |
|---|---|
| **Dive** | `bisector` — along the bisector of the corner (a “dog-bone”); `wall-in`, `wall-out` — along the incoming or the outgoing wall (a “T-bone”) |
| **Corners from, °**, **Corners up to, °** | In which angles between the walls the dive is made |
| **Overcut, mm** | How much farther to dive than the geometry requires |
| **A bone that does not fit** | What to do if a wall at the corner is shorter than the bone: `sideways` — dive sideways, `skip` — leave the corner as it is |

The depth of the dive is calculated so that the cutter reaches the vertex of the corner of the part: along the bisector of a right angle — 0.41 of the radius, along a wall — the radius.

**A bone that does not fit** is the case of a narrow slot. In a slot 2 mm wide made with a 1.9 mm cutter, the path of the cutter at the end of the slot is a segment of 0.1 mm, and there is no room to dive along the bisector from its ends. Then the dive goes sideways: along the short end wall, into the long one, no farther than the cutter radius. Two such dives make a “T” at the end of the slot.

The hook script itself is a walk over the vertices of every contour:

```js
function corners(lines, p, tp) {
    var r = tp.tool.diameter / 2;
    return lines.map(function (path) {
        var src = path.points, n = src.length, out = [];
        for (var i = 0; i < n; ++i) {
            var c = src[i];
            var a = src[(i + n - 1) % n], b = src[(i + 1) % n];
            var isCorner = path.closed || (i > 0 && i < n - 1);       // ends of an open path are not corners
            var straight = a.bulge == 0 && c.bulge == 0;              // both walls are straight segments
            var dive = isCorner && straight ? relief(a, c, b, r, p, tp) : null;
            if (dive) out.push({ x: c.x, y: c.y, bulge: 0 }, dive);   // reach the corner, dive
            out.push(c);                                              // and come back
        }
        path.points = out;
        return path;
    });
}
```

The `relief` function decides whether this corner needs a dive and calculates its vertex. A dive is made only where the path turns **away from** the part: `tp.materialLeft` tells on which side the part is. The whole function is in the example file.

With a dive along the bisector, corners 90…90, a zero overcut and `skip`, the toolpath is the same as the toolpath with the built-in trimming.

The same bones also come as a ready toolpath script: `profile.js` in the [Scripted](help:gctoolpath/index.md#profile-with-dog-bones) form — no files to copy.

## From the command line

The [operation commands](help:ggeasy/cli.md#operation-commands) calculate with the same hook scripts as the forms.

| Command parameter | What it does |
|---|---|
| `hooks=no` | Calculate without the hook script |
| `hook-<option>=<value>` | An option of the hook script; the name is written with dashes: `minAngle` — `hook-min-angle=45` |

```
profile tool="mill 1.9" depth=board side=inside hook-min-angle=90 hook-max-angle=90 hook-tight=sideways
```

The command does not read the values remembered by the form: the options that are not named take the defaults of the hook script.
