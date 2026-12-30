# Writing a script

A shape script is a `*.js` file in the [scripts folder](index.md#scripts-folder). It declares parameters and a build function; the program shows the parameters in the editor table and calls the build function each time the shape changes. The built-in `gear.js` is a detailed example with comments.

## Script structure

A script must declare two things:

```js
var params = { ... };           // parameters and their default values
function build(p, sh) { ... }   // builds the geometry
```

`build(p, sh)` is called each time the shape is recalculated: when a parameter changes, the shape is moved or the script file changes.

- `p` holds the current parameter values: `p.module`, `p.teeth`, …
- `sh` is the drawing API, see [below](#primitives). You do not need to return anything: the result is everything added through `sh`.

If the script throws an exception or has an error, the shape is empty, and the error text with the line number is shown in the editor (see [Errors and limits](index.md#errors-and-limits)).

Scripts run in the JavaScript engine built into Qt. Each script has its own engine: global variables of one script are not visible to another. There is no access to files or the network.

## Parameters

`params` is an object: the key is the parameter name, the value is a number or an object that describes the parameter:

```js
var params = {
    teeth: { value: 20, min: 4, max: 500, step: 1, decimals: 0, description: "Teeth" },
    bore: 6                      // just a number: the default value
};
```

<!-- script-api: Param -->
| Field | What it sets | Default |
|---|---|---|
| `value` | Default value | 0 |
| `min` | Lower limit of the table field | −1,000,000 |
| `max` | Upper limit | 1,000,000 |
| `step` | Step of the field arrows | 1 |
| `decimals` | Number of decimal places | 3 |
| `description` | Label of the table row. If there is no label, the parameter name is shown | — |

- Parameters are numeric only; a boolean value is read as 0 or 1.
- The table rows follow the order in which the parameters are declared.
- The table field restricts input to the limits and the number of decimal places, but it is better for the script to round whole numbers itself: `Math.round(p.teeth)`.

## Coordinates, angles, arcs

- Coordinate system of the shape: the center is (0, 0), X points right, Y points up, the units are millimeters. The program moves the result to the center of the shape.
- Angles are in degrees, measured counterclockwise from the X axis.
- Arc direction: `ccw = true` is counterclockwise, `false` is clockwise.
- Bulge, as in DXF: `bulge = tan(θ/4)`, where θ is the central angle of the arc. The sign sets the direction: greater than zero is counterclockwise, less than zero is clockwise, 0 is a straight segment, 1 is a semicircle.

## Primitives

Each call adds a separate contour.

<!-- script-api: Shape -->
| Call | What it adds |
|---|---|
| `sh.line(x1, y1, x2, y2)` | A segment, an open contour of two points |
| `sh.circle(cx, cy, diameter)` | A circle given by its center and **diameter**, closed, counterclockwise. Adds nothing if `diameter <= 0` |
| `sh.rectangle(cx, cy, width, height, angleDeg = 0)` | A rectangle given by its center and dimensions, rotated by `angleDeg` around the center. Closed, counterclockwise. Adds nothing if the width or height is zero |
| `sh.arc(cx, cy, radius, startDeg, sweepDeg)` | An arc given by its center, radius, start angle and sweep. `sweepDeg > 0` is counterclockwise, `< 0` is clockwise; `|sweepDeg| >= 360` gives a closed circle that starts at `startDeg`. An open contour |
| `sh.arcBulge(x1, y1, x2, y2, bulge)` | An arc from the first point to the second, given by the bulge |
| `sh.arcC(x1, y1, x2, y2, cx, cy, ccw = true)` | An arc from the first point to the second, given by the center and direction. The radius is the distance to the first point; the second point must lie on the same circle |
| `sh.polyline(points, closed = false)` | A contour from an array of vertices |

A vertex in `sh.polyline` is an array `[x, y]` or `[x, y, bulge]`, or an object `{x: …, y: …, bulge: …}`. The bulge of a vertex applies to the segment that **leaves** it and goes to the next vertex; in a closed contour, the segment from the last vertex goes to the first. For example, a square whose right side is bent outward into a semicircle:

```js
sh.polyline([[0, 0], [10, 0, 1], [10, 10], [0, 10]], true);
```

## Contour builder

The builder is a convenient way to draw a complex contour:

<!-- script-api: Builder, sh: Shape -->
| Call | What it does |
|---|---|
| `var pl = sh.begin(x, y)` | Starts a contour at the point (x, y) |
| `pl.lineTo(x, y)` | A segment to the point |
| `pl.arcTo(x, y, bulge)` | An arc to the point, given by the bulge |
| `pl.arcToC(x, y, cx, cy, ccw = true)` | An arc to the point, given by the center and direction |
| `pl.arcToR(x, y, r, large = false)` | An arc to the point, given by the radius. The sign of `r` is the direction: `+` counterclockwise, `−` clockwise. `large = true` gives the large arc (more than 180°). If `|r|` is less than half the distance to the point, the result is a semicircle |
| `pl.close()` | Closes the contour. If the last point coincides with the first, it is removed and its arc becomes the closing one |
| `pl.end()` | Leaves the contour open. Optional: an unfinished contour is included in the result too |

All calls except `close` and `end` return the builder, so they can be chained:

```js
sh.begin(0, 0).lineTo(10, 0).arcTo(10, 10, 0.5).lineTo(0, 10).close();
```

## Helper functions

<!-- script-api: Shape -->
| Call | What it returns |
|---|---|
| `sh.bulge(x1, y1, x2, y2, cx, cy, ccw = true)` | The bulge of an arc from the first point to the second, given by the center and direction; use it to build vertices for `sh.polyline` |
| `sh.polar(r, deg)` | The point `{x, y}` at the distance `r` from (0, 0) at the angle `deg` |
| `sh.deg2rad(deg)` | Degrees converted to radians |
| `sh.rad2deg(rad)` | Radians converted to degrees |

`console.log(...)` writes to the GGEasy log. You can stop the script at a line and look at the variables in the [script editor](help:gcode/editor.md#debugging).

## Example: flange

A disk with holes around a circle and a slot in the center. Save the text to a `flange.js` file in the scripts folder, and it will appear in the **Script:** list.

```js
var params = {
    diameter: { value: 40,  min: 1,   max: 1000, step: 1,   decimals: 2, description: "Outer diameter, mm" },
    holes:    { value: 6,   min: 0,   max: 100,  step: 1,   decimals: 0, description: "Holes" },
    pcd:      { value: 30,  min: 0,   max: 1000, step: 0.5, decimals: 2, description: "Hole circle diameter, mm" },
    hole:     { value: 3.2, min: 0.1, max: 100,  step: 0.1, decimals: 2, description: "Hole diameter, mm" },
    slot:     { value: 10,  min: 0,   max: 500,  step: 1,   decimals: 2, description: "Slot length, mm" }
};

function build(p, sh) {
    sh.circle(0, 0, p.diameter);                 // outer contour

    var n = Math.round(p.holes);
    for (var i = 0; i < n; i++) {                // holes around the circle
        var c = sh.polar(p.pcd / 2, 360 * i / n);
        sh.circle(c.x, c.y, p.hole);
    }

    if (p.slot > 0) {                            // slot with rounded ends
        var h = p.slot / 2, r = 2;
        sh.begin(-h, -r)
          .lineTo(h, -r)
          .arcTo(h, r, 1)                        // counterclockwise semicircle
          .lineTo(-h, r)
          .arcTo(-h, -r, 1)
          .close();
    }
}
```

In an operation, the contours inside the outer circle become holes: nesting is worked out over all selected contours (see [Shapes in operations](help:shape/index.md#shapes-in-operations)).
