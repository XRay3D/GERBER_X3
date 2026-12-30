# Lines

A set of paths, closed contours and open lines, in order.

**Available in:** [G-code generation](generate.md), [toolpath scripts](toolpaths.md), [hook scripts](hooks.md), [shapes](shapes.md).

**How to get it:** [`region.contours()`](region.md#form), `region.loops(…)`, `tp.open()`, [`geo.lines(…)`](geo.md#building). In a hook script it is the value of most points.

Each call except `add()` returns new lines and does not touch the original ones.

## Form

<!-- script-api: Lines -->
| Function | What it does | Returns |
|---|---|---|
| `lines.subtract(region, …)` | Cut: what is **outside** the region | Lines |
| `lines.intersect(region, …)` | Cut: what is **inside** the region | Lines |
| `lines.offset(delta)` | A strip of the width `delta` around the lines | [Region](region.md) |
| `lines.reversed(on = true)` | Every line backwards; `on = false` leaves them as they are | Lines |
| `lines.flatten(tolerance = 0.005)` | Arcs as chords that deviate by no more than `tolerance` | Lines |

## Going through the paths

<!-- script-api: Lines -->
| Function | What it does | Returns |
|---|---|---|
| `lines.map(fn)` | Passes every [path](path.md) through your function: path → path, an array of paths, or `null` (drop it) | Lines |
| `lines.filter(fn)` | Only the paths for which the function returned `true` | Lines |
| `lines.sortBy(fn)` | In ascending order of the number the function returned for a path | Lines |
| `lines.forEach(fn)` | Calls the function for every path; the lines do not change | the same Lines |
| `lines.add(other)` | Appends lines to the end, **in place** | the same Lines |

## Properties and data

<!-- script-api: Lines -->
| | What it is | Type |
|---|---|---|
| `lines.count` | The number of paths | number |
| `lines.empty` | There are no paths | `true` or `false` |
| `lines.length` | The total length, mm | number |
| `lines.bounds` | The bounding box of all the paths | [Bounds](path.md#bounds) |
| `lines.toArray()` | The paths as a plain array | array of [Path](path.md) |

## Operation steps

These steps know the tool and the job, so only [toolpath scripts](toolpaths.md) and [hook scripts](hooks.md) have them.

<!-- script-api: Lines -->
| Function | What it does | Returns |
|---|---|---|
| `lines.order(mode)` | The contours of a profile in the order of travel (from inside out), turned according to the side and direction from the form. `mode` is `"byDepth"` (default) or `"byBranch"` | Lines |
| `lines.nearest(point)` | From the nearest one to the nearest, starting at `point`, usually `tp.start` | Lines |
| `lines.merge(glue, loops)` | Joins the lines whose ends are no farther apart than `glue`; `loops = true` closes those that meet | Lines |
| `lines.direction()` | Turns the lines according to the direction from the form: conventional means reversed | Lines |
| `lines.trimEnds()` | Open lines shortened by the radius at each end; those shorter than the diameter are removed | Lines |
| `lines.dogBones(convent)` | Dives along the bisector in inner right angles, the built-in “corner trimming” of a profile. `convent = true`: the contours are already turned for conventional milling | Lines |
| `lines.solidLines()` | Without lines of fewer than two vertices | Lines |
| `lines.swept()` | The strip the tool removes going along the lines | [Region](region.md) |
| `lines.stack()` | The loops by plunge groups: nested ones no farther apart than the diameter go in one chain from inside out | array of Lines |
| `lines.each()` | Every line separately | array of Lines |

## Details

### subtract(region)

The lines are cut exactly at the boundary of the region, arcs stay arcs. A closed contour that the boundary crosses falls into open pieces; one that it does not cross stays whole or disappears. This is, for example, how to go around a clamp:

```js
var clamp = geo.circle(30, 0, 12);
var free  = geo.lines(path).subtract(clamp);      // the pieces of the path outside the clamp
```

### map(fn)

The function gets `(path, index)`. You can change the path right in it: it is a copy.

```js
var wave = lines.map(function (path) {
    if (path.length < 1.0) return null;           // drop the short ones
    path.points.forEach(function (v) { v.y += 0.02 * Math.sin(v.x); });
    return path;
});
```

### offset(delta)

`delta` is the full width of the strip. The strip of a closed contour is a ring and not a filled area; `geo.region(lines)` gives the filled one.

## See also

- [Path](path.md): one path and its points
- [Region](region.md)
