# File

The object of a generation script: the toolpaths, the depths, the output of G-code lines and everything about this program.

**Available in:** [G-code generation](generate.md).

**How to get it:** the parameter of the function `generate(file)`.

```js
function generate(file) {
    forEachTile(file, function (file, pathss) {
        pathss.forEach(function (paths) {
            paths.forEach(function (path) {
                file.getDepths().forEach(function (z) {
                    file.startPath(path.points[0].x, path.points[0].y);
                    plungeTo(file, z);
                    appendLines(file, file.pathLines(path));
                    file.endPath();
                });
            });
        });
    });
}
```

## Toolpaths and depths

<!-- script-api: File -->
| | What it is | Type |
|---|---|---|
| `file.getToolPaths(ox, oy)` | The toolpaths shifted by `ox`, `oy` for a layout copy: an array of groups, each one of [paths](path.md). The roughing groups come first, followed by the groups of the [finishing pass](help:gcode/form.md#finishing-pass), if it is on | array of arrays of [Path](path.md) |
| `file.finishFrom` | The number of the first finishing group; without a finishing pass, the number of all groups | number |
| `file.getDepths()` | Z of the depth passes, from the top one to the bottom: numbers below zero | array of numbers |
| `file.getDepthsTo(depth)` | The same down to a depth of your own, a positive one, from the surface | array of numbers |
| `file.getFinishDepths()` | Z of the finishing pass | array of numbers |
| `file.linkIsFree(i, x1, y1, x2, y2)` | Whether a straight move at depth from point to point cuts nothing extra: the whole strip of the tool lies inside what the toolpaths of group `i` clear. Otherwise a lift is needed | `true` or `false` |
| `file.options` | Values of the [options](option.md) the script declared in `options`: `file.options.retract` | object |
| `file.param(name)` | A parameter of the toolpath by its name; `undefined` if there is none | any |
| `file.spiralRamp` | Ramp down along the contour instead of plunging | `true` or `false` |
| `file.notTile` | Do not lay out copies even if the layout is on | `true` or `false` |
| `file.ext` | An additional object of the operation; a profile has [bridges](bridges.md), the others have none | [Bridges](bridges.md) |

## Output

<!-- script-api: File -->
| Function | What it does | Returns |
|---|---|---|
| `file.startPath(x, y)` | The approach to the start of a toolpath: a rapid move and the descent to the surface | — |
| `file.endPath()` | The exit with a rise to the clearance height | — |
| `file.pathLines(path, depth)` | The G-code lines of a path. Without `depth`, at the current depth; with it, descending to `depth` along the path | array of strings |
| `file.drillCycle(points, depths, fullRetract)` | Writes the holes with the [cycle of the post](post.md#drillctx-holes). `false`: the post has no cycles or declines this case, and the script writes the holes itself | `true` or `false` |
| `file.addLine(line)` | Appends a line to the program as it is | — |
| `file.formatted(words)` | A block from an array of words: removes repeated values, writes arcs as the post requires, applies the skew compensation | string |
| `file.comment(text)` | A comment in the style of the post | string |
| `file.spindleOn()` | The lines of the post: spindle on | string |
| `file.spindleOff()` | The lines of the post: spindle off | string |
| `file.laserOn(dynamic)` | The lines of the post: laser on; `dynamic` means dynamic power | string |
| `file.laserOff()` | The lines of the post: laser off | string |

<!-- script-api: File -->
| Property | What it is | Type |
|---|---|---|
| `file.z` | The current depth. A descent of your own has to be written here too | number |
| `file.arcTurns` | The post accepts several turns of a helix in one line, with the `P` word | `true` or `false` |

## Words of a block

Your own block for `file.formatted([...])` is made of them.

<!-- script-api: File -->
| | What it is | Type |
|---|---|---|
| `file.g0()` | The `G0` word: a rapid move | string |
| `file.g1()` | The `G1` word: a straight move at the feed rate | string |
| `file.g2()` | The `G2` word: a clockwise arc | string |
| `file.g3()` | The `G3` word: a counterclockwise arc | string |
| `file.fmtX(x)` | The X word with a number | string |
| `file.fmtY(y)` | The Y word with a number | string |
| `file.fmtZ(z)` | The Z word with a number | string |
| `file.fmtI(i)` | The I word with a number: the arc center along X from its start | string |
| `file.fmtJ(j)` | The J word with a number: the arc center along Y from its start | string |
| `file.fmtS(speed)` | The S word with a number: the speed or the power | string |
| `file.fmtF(feed)` | The F word with a number: the feed rate | string |
| `file.strFeed` | The ready F word with the feed rate | string |
| `file.strPlungeFeed` | The ready F word with the plunge rate | string |
| `file.strSpindle` | The ready S word with the spindle speed | string |

## Tool and program

<!-- script-api: File -->
| | What it is | Type |
|---|---|---|
| `file.tool` | The tool; `diameter` is at the depth of cut | [Tool](tool.md) |
| `file.properties` | The project properties | [Properties](properties.md) |
| `file.laser` | The tool is a laser | `true` or `false` |
| `file.feedRate` | The feed rate, mm/min | number |
| `file.plungeRate` | The plunge rate, mm/min | number |
| `file.spindleSpeed` | The spindle speed, rpm | number |
| `file.name` | The name of the G-code file | string |
| `file.programName` | The name of the program | string |

## Drilling and threading

<!-- script-api: File -->
| | What it is | Type |
|---|---|---|
| `file.slotMilling` | Drilling: the toolpaths are slots to mill and not hole centers | `true` or `false` |
| `file.inside` | An internal thread, in a hole; otherwise an external one | `true` or `false` |
| `file.climb` | Threading: climb milling | `true` or `false` |
| `file.leftHand` | A left-hand thread | `true` or `false` |
| `file.threadPitch` | The thread pitch, mm | number |
| `file.threadHoleDiam` | The diameter of the hole or rod for the thread, mm | number |
| `file.starts` | The number of thread starts | number |
| `file.circle` | Threading: a full circle at the bottom | `true` or `false` |
| `file.chamfer` | Threading: cut a chamfer with the thread mill | `true` or `false` |

## Details

### pathLines(path, depth)

Any path will do: from `file.getToolPaths()`, changed by the script or built with [`geo`](geo.md). The [post](post.md) sets the block format, the arcs and the numbering, and the [skew compensation](help:gcode/settings.md#machine-axes-skew) is already applied, all as for the built-in operations.

- Without `depth` the path is passed at the current depth `file.z`. The tool must already be at its start.
- With `depth` the tool descends from the current depth to `depth` evenly along the path: this is how a spiral ramp is written. `depth` is Z, that is, a number below zero. After this `file.z` equals `depth`.
- Backwards: `file.pathLines(path.reversed())`.

The lines do not get into the program by themselves: `appendLines(file, lines)` or `file.addLine()` appends them.

### formatted(words)

```js
file.addLine(file.formatted([file.g1(), file.fmtX(x), file.fmtY(y), file.strFeed]));
```

You can write arcs with I and J for any post: they are converted to R or chords here. A line that the script puts together itself and passes directly to `file.addLine()` gets no skew compensation.

### addLine(line)

A line with `NaN`, `undefined`, `null` or `Infinity` is an error: this is what a typo in a field name gives, and a machine must not get it.

## See also

- [G-code generation](generate.md)
- [Functions of common_gcode.js](common.md)
