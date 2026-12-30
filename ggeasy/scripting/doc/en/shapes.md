# Shapes

A shape script is a `*.js` file in the `shapes` folder of the [scripts folder](index.md#where-the-scripts-are). It declares options and a build function; the program shows the options in the table of the [shape editor](help:shscript/index.md#editor) and calls the build function on every change. The built-in `gear.js` is a detailed example with comments.

## Script structure

```js
var options = [
    { name: "diameter", type: "number", min: 1, max: 1000, default: 40,
      label: { en: "Diameter, mm", ru: "Диаметр, мм" } },
];

function build(p, sh) {
    sh.circle(0, 0, p.diameter);
}
```

| Part | What it is |
|---|---|
| `options` | The [options](option.md) of the shape: numbers and check boxes. Not required |
| `build(p, sh)` | Builds the shape. `p` holds the values of the options, `sh` [builds the contours](shape.md). Required |

`build` is called each time the shape is recalculated: an option changes, the shape is moved, the file changes. You do not need to return anything: the result is everything added through `sh`. So the function has to be fast: it is given [3 seconds](help:shscript/index.md#errors-and-limits).

If the script throws an exception or has an error, the shape is empty, and the error text with the line number is shown in the shape editor.

Each script has a JavaScript engine of its own: global variables of one script are not visible to another. There is no access to files or the network. `console.log(...)` writes to the log; you can stop the script at a line in the [script editor](editor.md#debugging).

## Two ways to build

**Contour by contour** — with `sh`: `sh.circle`, `sh.rectangle`, `sh.polyline`, the builder `sh.begin(x, y).lineTo(…)`. The operation works out the nesting: a circle inside a circle becomes a hole.

**With boolean operations** — with [`geo`](geo.md): bodies are united, holes are subtracted, and the result is added with one call of `sh.add()`:

```js
function build(p, sh) {
    var body = geo.unite(geo.rectangle(0, 0, 60, 16), geo.circle(-30, 0, 16), geo.circle(30, 0, 16));
    sh.add(body.subtract(geo.circle(-30, 0, 5), geo.circle(30, 0, 5)));
}
```

Both ways can be mixed in one shape.

## Coordinates and angles

- The center of the shape is (0, 0), X points right, Y points up, the units are millimeters. The program moves the result to the center of the shape.
- Angles are in degrees, counterclockwise from the X axis.
- Arc direction: `ccw = true` is counterclockwise, `false` is clockwise.
- An arc between two points is given by its [bulge](path.md#point), as in DXF.

It is better to round whole numbers in the script itself: `Math.round(p.teeth)`.

## See also

- [Shape](shape.md), [Builder](builder.md), [Geo](geo.md)
- [Example: a flange](examples.md#shape-a-flange) and [a bracket made by boolean operations](examples.md#shape-by-boolean-operations)
- [The Script shape](help:shscript/index.md): how to put it on the canvas
