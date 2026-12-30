# Builder

The builder of a shape contour: it leads a line from point to point.

**Available in:** [shapes](shapes.md).

**How to get it:** `sh.begin(x, y)`.

```js
sh.begin(0, 0).lineTo(10, 0).arcTo(10, 10, 0.5).lineTo(0, 10).close();
```

## Functions

<!-- script-api: Builder -->
| Function | What it does | Returns |
|---|---|---|
| `pl.lineTo(x, y)` | A segment to the point | Builder |
| `pl.arcTo(x, y, bulge)` | An arc to the point by its [bulge](path.md#point) | Builder |
| `pl.arcToC(x, y, cx, cy, ccw = true)` | An arc to the point by the center and direction | Builder |
| `pl.arcToR(x, y, r, large = false)` | An arc to the point by the radius. The sign of `r` is the direction: plus is counterclockwise, minus is clockwise. `large = true` gives the large arc, more than 180° | Builder |
| `pl.close()` | Closes the contour | — |
| `pl.end()` | Leaves the contour open. Not required: an unfinished contour gets into the result too | — |

## Details

### arcToR(x, y, r, large)

If the radius is less than half the distance to the point, the result is a semicircle.

### close()

If the last point coincides with the first one, it is removed, and its arc becomes the closing one.

## See also

- [Shape](shape.md)
