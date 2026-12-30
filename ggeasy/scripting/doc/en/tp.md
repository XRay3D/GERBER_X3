# Tp

The calculation of a toolpath: what is selected, what cuts it and how deep, and where to hand over the result.

**Available in:** [toolpath scripts](toolpaths.md), [hook scripts](hooks.md).

**How to get it:** a parameter of the function `build(p, tp)` of a toolpath script and the third parameter of the functions of a hook script.

```js
function build(p, tp) {
    var d = tp.tool.diameter;
    tp.cutEach(tp.source().offset(d).contours().order());
}
```

## Source and job

<!-- script-api: Tp -->
| | What it is | Type |
|---|---|---|
| `tp.source()` | The selected closed contours | [Region](region.md) |
| `tp.open()` | The selected open lines | [Lines](lines.md) |
| `tp.tool` | The tool of the calculation | [Tool](tool.md) |
| `tp.toolCount` | How many tools are selected | number |
| `tp.laser` | The tool is a laser | `true` or `false` |
| `tp.depth` | The depth from the form, mm | number |
| `tp.side` | The side from the form: `"outer"`, `"inner"`, `"on"` | string |
| `tp.direction` | The direction from the form: `"climb"` or `"conventional"` | string |
| `tp.allowance` | The allowance of the [finishing pass](toolpaths.md#finishing-pass) from the form, mm; 0 means there is no finishing pass | number |
| `tp.materialLeft` | For contours after `order()`: the part is on the left of travel | `true` or `false` |
| `tp.start` | The point to count “the nearest” from: the tool comes there before the program | `{ x, y }` |
| `tp.weld` | The tolerance for welding the ends of strokes, mm: closer ends count as one point | number |
| `tp.glue` | The glue of the project, mm: the ends of lines this far apart are joined | number |

## Result

<!-- script-api: Tp -->
| | What it is | Returns |
|---|---|---|
| `tp.cut(lines, depth)` | One plunge group: the tool goes down once and passes all these lines | — |
| `tp.cutEach(lines, depth)` | Every line is a plunge group of its own | — |
| `tp.finish(lines)` | A finishing pass along these lines | — |
| `tp.passes()` | The groups handed over so far | array of [Lines](lines.md) |
| `tp.setPasses(groups, depths)` | Replaces the groups: `groups` is an array of lines, for example from `lines.stack()` | — |
| `tp.area(region)` | What is cleared: the region is filled on the canvas, and the pocket strategy links loops at depth only inside it | — |
| `tp.strategy` | The [output strategy](toolpaths.md#result): `"profile"`, `"pocket"`, `"raster"` | string |
| `tp.view` | The [view on the canvas](toolpaths.md#view-on-the-canvas) | array of strings |

`depth` is an optional depth of the group itself, see [Depth as a surface](toolpaths.md#depth-as-a-surface).

## Progress and errors

<!-- script-api: Tp -->
| Function | What it does |
|---|---|
| `tp.error(text)` | Stops the calculation with this message |
| `tp.message(text)` | The caption of the progress of the calculation |
| `tp.progress(value, max)` | The progress bar: `value` of `max` is done |

## Steps as free functions

Every [step of a region](region.md#operation-steps) and [step of lines](lines.md#operation-steps) is a function of `tp` too: `tp.offset(region, d)` is the same as `region.offset(d)`. The steps that take an array need this: `tp.fillArea(bodies, forbidden, minFeature)`, `tp.nearest(groups, tp.start)`.

Building and boolean operations belong to [`geo`](geo.md).

## See also

- [Toolpath scripts](toolpaths.md), [Hook scripts](hooks.md)
