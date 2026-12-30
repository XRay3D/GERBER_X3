# Shape

Builds a shape: each call adds a contour.

**Available in:** [shapes](shapes.md).

**How to get it:** the second parameter of the function `build(p, sh)`.

```js
function build(p, sh) {
    sh.circle(0, 0, p.diameter);
    sh.rectangle(0, 0, p.slot, 4);
}
```

The center of the shape is (0, 0), the units are millimeters, the angles are degrees, counterclockwise from the X axis.

## Functions

<!-- script-api: Shape -->
| Function | What it adds |
|---|---|
| `sh.add(what)` | Something ready from [`geo`](geo.md): a region (the boundaries of bodies and holes), lines, a path, or an array of them |
| `sh.line(x1, y1, x2, y2)` | A segment, an open contour of two points |
| `sh.circle(cx, cy, diameter)` | A circle by its center and **diameter**, counterclockwise. Nothing if `diameter <= 0` |
| `sh.rectangle(cx, cy, width, height, angleDeg = 0)` | A rectangle by its center and dimensions, rotated by `angleDeg` around the center. Nothing if the width or height is zero |
| `sh.arc(cx, cy, radius, startDeg, sweepDeg)` | An arc, an open contour. `sweepDeg > 0` is counterclockwise, `< 0` is clockwise; `|sweepDeg| >= 360` gives a closed circle that starts at `startDeg` |
| `sh.arcBulge(x1, y1, x2, y2, bulge)` | An arc from the first point to the second by its [bulge](path.md#point) |
| `sh.arcC(x1, y1, x2, y2, cx, cy, ccw = true)` | An arc from the first point to the second by the center and direction. The radius is the distance to the first point; the second one must lie on the same circle |
| `sh.polyline(points, closed = false)` | A contour from an array of points `[x, y]`, `[x, y, bulge]` or `{ x, y, bulge }` |
| `sh.begin(x, y)` | Starts a contour at a point and returns its [builder](builder.md) |

## Details

### add(what)

```js
var plate = geo.region(geo.rectangle(0, 0, 60, 40));
sh.add(plate.subtract(geo.circle(-20, 0, 6), geo.circle(20, 0, 6)));
```

A region gives its outer contours and holes as separate contours: from then on they behave the same as those drawn one by one.

### polyline(points, closed)

A square whose right side is bent outward into a semicircle:

```js
sh.polyline([[0, 0], [10, 0, 1], [10, 10], [0, 10]], true);
```

## See also

- [Builder](builder.md), [Geo](geo.md)
- [Example: a flange](examples.md#shape-a-flange)
