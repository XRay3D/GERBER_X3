# Generation scripts

GGEasy itself calculates the toolpath, that is, the geometry of the passes. A JavaScript script turns it into G-code text. The script decides how to follow the toolpath: whether to go down in a spiral or straight, how many depth passes to make, how to pass over bridges. The [postprocessor](posts.md) chooses the G-code words.

Usually you do not need to touch the scripts: the built-in ones cover all operations. This page is for those who want to change how they work.

## Where they are

The scripts are in the `scripts` folder of the program data, next to the tool database:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\XrSoft\GGEasy\scripts` |
| Linux | `~/.local/share/XrSoft/GGEasy/scripts` |
| macOS | `~/Library/Application Support/XrSoft/GGEasy/scripts` |

To open it, use the **Open scripts folder** button in the [G-code settings](settings.md#common-settings). In version 1.0.1 and earlier, on Windows and Linux the folder was next to the program. If you install the new version over the old one, on its first start GGEasy moves your own scripts and the built-in ones that you edited from there.

What is in the folder:

| File | Operation |
|---|---|
| `common_gcode.js` | Common functions, loaded before the script of any operation |
| `profile.js` | Profile, including bridges |
| `pocketoffset.js` | Pocket |
| `pocketraster.js` | Raster pocket |
| `drilling.js` | Drilling |
| `thermal.js` | Thermal relief |
| `crosshatch.js` | Crosshatch |
| `voronoi.js` | Voronoi diagram |
| `threading.js` | Thread |
| `toolpath.js` | Scripted |

Two more folders next to them hold scripts of another kind — they change not the text but the paths themselves:

| Folder | What is in it |
|---|---|
| `toolpaths` | [Toolpath scripts](help:gctoolpath/scripting.md): a toolpath built entirely by a script |
| `hooks` | [Hook scripts](hooks.md): changing the data inside a built-in operation |

When GGEasy starts, it puts the built-in scripts into the folder:

- there is no such file, or you have not changed it — GGEasy writes the current version and skips a file that is already the same;
- you edited the file, and the built-in one is still the same — GGEasy leaves your file alone;
- you edited the file, and a new version of GGEasy has a different one — GGEasy replaces it, saves yours in `scripts/backup/<date and time>` and shows a message with the list. Copy your changes over from there if you still need them.

GGEasy never touches files with other names. So it is better to keep a big change in a file of your own and set it in the settings. It is convenient to edit scripts in the [script editor](editor.md): it suggests what GGEasy provides, shows errors and restores an original script with one button.

You can set your own script for an operation in the settings: **Service → Settings**, the **G-Code** tab, the tab of the operation, the **G-code generation script:** field. See [G-code settings](settings.md#operation-tabs). The file `common_gcode.js` is taken from the same folder as your script, if it is there.

## When the script runs

The script is read again each time the G-code text is rebuilt: when you create or save a toolpath, change its side or confirm the G-code properties. Your edits take effect without restarting GGEasy.

## Errors

There is no fallback generator. If the script fails, the G-code text is replaced by one line, a comment with the reason:

| Comment in the program | Reason |
|---|---|
| `ERROR: no G-code script for …` | There is no script file at the specified path |
| `ERROR: <file>.js:<line>: …` | An error in the script or a refusal by the operation, for example when a bridge does not touch the toolpath. A script without a `generate` function also ends up here |

The same error is written to the program log. You cannot save such a program: the message “Error in the G-code script:” appears with the reason. If several toolpaths are being saved to one file, an error in one of them stops the whole file from being written.

## What is inside

The script of an operation declares the function `generate(file)`. Everything it needs comes from the `file` object, listed [below](#toolpaths-and-depths).

For your own lines, get the coordinates through `file.formatted([...])`, for example `file.formatted([file.g1(), file.fmtX(x), file.fmtY(y)])`. This function removes repeated values, writes arcs as the [post](posts.md) requires (in a script you can write them with I and J for any post) and applies the [axes skew compensation](settings.md#machine-axes-skew). A line that the script puts together itself and passes directly to `file.addLine()` is not compensated.

The file `common_gcode.js` has ready-made functions: going through the layout copies (`forEachTile`), a laser pass, a profile with a spiral ramp, a pocket, a raster.

`forEachTile(file, callback)` passes only the roughing groups to the function of the operation, and writes the finishing groups itself right after them. So an operation script written for an earlier version gets the finishing pass without any changes. To write it differently, pass your own function `(file, pathss, from)` as the third parameter.

If files from an earlier version are still in the `scripts` folder, the finishing pass is written like ordinary toolpaths, in depth steps. GGEasy before 0.9.15 did not update them by itself. Delete `common_gcode.js` and `profile.js` and restart GGEasy: the new ones will be unpacked.

### Toolpaths and depths

<!-- script-api: File -->
| | |
|---|---|
| `file.getToolPaths(ox, oy)` | The toolpaths shifted by `ox`, `oy` for a layout copy: an array of groups, each one an array of [paths](#path). The roughing groups come first, followed by the groups of the [finishing pass](form.md#finishing-pass), if it is on |
| `file.finishFrom` | The number of the first finishing group; without a finishing pass, the number of all groups |
| `file.getDepths()` | Z of the depth passes, from the top one to the bottom: numbers below zero |
| `file.getDepthsTo(depth)` | The same down to a depth of your own — a positive one, from the surface |
| `file.getFinishDepths()` | Z of the finishing pass |
| `file.linkIsFree(i, x1, y1, x2, y2)` | Whether a straight move at depth from point to point cuts nothing extra: the whole strip of the tool lies inside what the toolpaths of group `i` clear. Otherwise a lift is needed |
| `file.param(name)` | A parameter of the toolpath by its name; `undefined` if there is none |
| `file.spiralRamp` | Ramp down along the contour instead of plunging |
| `file.notTile` | Do not lay out copies even if the layout is on |
| `file.ext` | An additional object of the operation; a profile has [bridges](#profile-bridges), the others have none |

### Output

<!-- script-api: File -->
| | |
|---|---|
| `file.startPath(x, y)` | The approach to the start of a toolpath: a rapid move and the descent to the surface |
| `file.endPath()` | The exit with a rise to the clearance height |
| `file.savePathLines(i, j, reversed, perimeter, depth)` | The G-code lines of path `j` of group `i`. `reversed` — backwards. If `perimeter` and `depth` are not zero, it descends to `depth` along a spiral, otherwise it stays at the current depth |
| `file.drillCycle(points, depths, fullRetract)` | Write the holes with the [cycle of the post](posts.md#helix-and-drilling-cycles). `false` — the post has no cycles or declines this case: the script writes the holes itself |
| `file.addLine(line)` | Append a line to the program as it is |
| `file.formatted(words)` | A block from an array of words: `file.formatted([file.g1(), file.fmtX(x), file.fmtY(y)])`. Removes repeated values, writes arcs as the post requires, applies the axes skew compensation |
| `file.g0()` | The `G0` word: a rapid move |
| `file.g1()` | The `G1` word: a straight move at the feed rate |
| `file.g2()` | The `G2` word: a clockwise arc |
| `file.g3()` | The `G3` word: a counterclockwise arc |
| `file.fmtX(x)` | The X word with a number |
| `file.fmtY(y)` | The Y word with a number |
| `file.fmtZ(z)` | The Z word with a number |
| `file.fmtI(i)` | The I word with a number: the arc center along X from its start |
| `file.fmtJ(j)` | The J word with a number: the arc center along Y from its start |
| `file.fmtS(speed)` | The S word with a number: the speed or the power |
| `file.fmtF(feed)` | The F word with a number: the feed rate |
| `file.strFeed` | The ready F word with the feed rate |
| `file.strPlungeFeed` | The ready F word with the plunge rate |
| `file.strSpindle` | The ready S word with the spindle speed |
| `file.comment(text)` | A comment in the style of the post |
| `file.spindleOn()` | The lines of the post: spindle on |
| `file.spindleOff()` | The lines of the post: spindle off |
| `file.laserOn(dynamic)` | The lines of the post: laser on; `dynamic` means dynamic power |
| `file.laserOff()` | The lines of the post: laser off |
| `file.arcTurns` | The post accepts several turns of a helix in one line, with the `P` word |
| `file.z` | The current depth. A descent of your own has to be written here too |

### Tool and toolpath

<!-- script-api: File -->
| | |
|---|---|
| `file.tool` | The [tool](#tool) as it is in the database |
| `file.properties` | The [project properties](#project-properties) from the G-Code Properties panel |
| `file.laser` | The tool is a laser |
| `file.toolDiameter` | The diameter at the cutting depth, mm: for an engraver, the width of the cone and not the shank diameter |
| `file.toolLength` | The length of the cutting edge, mm |
| `file.toolOneTurnCut` | The feed per revolution, mm |
| `file.feedRate` | The feed rate, mm/min |
| `file.plungeRate` | The plunge rate, mm/min |
| `file.spindleSpeed` | The spindle speed, rpm |
| `file.name` | The name of the G-code file |
| `file.programName` | The name of the program |

### Drilling and threading

<!-- script-api: File -->
| | |
|---|---|
| `file.fullRetract` | Drilling: leave the hole completely between the passes |
| `file.slotMilling` | Drilling: the toolpaths are slots to mill, not hole centers |
| `file.inside` | An internal thread, in a hole; otherwise an external one |
| `file.climb` | Threading: climb milling |
| `file.leftHand` | A left-hand thread |
| `file.threadPitch` | The thread pitch, mm |
| `file.threadHoleDiam` | The diameter of the hole or the rod to be threaded, mm |
| `file.starts` | The number of thread starts |
| `file.circle` | Threading: a full circle at the bottom |
| `file.chamfer` | Threading: cut a chamfer with the thread mill |

### Path

A path from `file.getToolPaths()` is an array of vertices with two more fields of its own.

<!-- script-api: Curve, vertex: Vertex -->
| | |
|---|---|
| `path.closed` | The path is closed |
| `path.perimeter` | The length of the path, mm |
| `vertex.x`, `vertex.y` | The coordinates of the vertex, mm |
| `vertex.bulge` | The bulge of the segment that starts at the vertex: 0 — a straight segment, otherwise an arc, `tan(angle / 4)`, above zero — counterclockwise |
| `vertex.type` | The segment that comes to the vertex: 0 — straight, 1 — a counterclockwise arc, −1 — a clockwise one |
| `vertex.cx`, `vertex.cy` | The center of that arc |

### Tool

`file.tool`, and `ctx.tool` in a postprocessor.

<!-- script-api: RawTool -->
| | |
|---|---|
| `tool.name` | The name of the tool |
| `tool.note` | The note |
| `tool.type` | The kind: 0 — drill, 1 — end mill, 2 — engraver, 3 — laser, 4 — thread mill |
| `tool.diameter` | The diameter, mm. At the cutting depth — `file.toolDiameter` |
| `tool.angle` | The angle, degrees; for a thread mill, the diameter to be threaded |
| `tool.lenght` | The length of the cutting edge, mm (the field name is misspelled, as in the database) |
| `tool.flutes` | The number of flutes |
| `tool.passDepth` | The pass depth, mm; for a thread mill, the thread pitch |
| `tool.stepover` | The stepover, mm |
| `tool.oneTurnCut` | The feed per revolution, mm |
| `tool.feedRate` | The feed rate, mm/min |
| `tool.plungeRate` | The plunge rate, mm/min |
| `tool.spindleSpeed` | The spindle speed, rpm; for a laser, the power |
| `tool.cuttingSpeed` | The cutting speed, m/min; 0 — the spindle speed is set by hand |
| `tool.id` | The number in the tool database |
| `tool.autoName` | The name is made by the program |

### Project properties

`file.properties`, and `ctx.properties` in a postprocessor: what is set in the [G-code properties](properties.md).

<!-- script-api: Properties, properties.tailing: Properties.tailing -->
| | |
|---|---|
| `properties.safeZ` | **Safe Z**: the height at the start and the end of the program |
| `properties.clearence` | **Clearance Z**: moves between toolpaths (the field name is misspelled) |
| `properties.plunge` | **Plunge Z**: the tool goes rapidly down to it |
| `properties.boardThickness` | The board thickness, mm |
| `properties.copperThickness` | The copper thickness, mm |
| `properties.glue` | The glue, mm: ends of lines this close are joined |
| `properties.home` | The Home marker: `x`, `y` |
| `properties.zero` | The Zero marker: `x`, `y` |
| `properties.pins` | The four pins: `x`, `y` |
| `properties.pinsUsed` | Which of the pins are on |
| `properties.pinsPlaced` | The pins are placed |
| `properties.workRect` | The work area: `x`, `y`, `width`, `height` |
| `properties.viewRect` | The visible part of the canvas: `x`, `y`, `width`, `height` |
| `properties.tailing` | The layout of copies |
| `properties.tailing.stepsX` | Copies along X |
| `properties.tailing.stepsY` | Copies along Y |
| `properties.tailing.spacingX` | The gap between copies along X, mm |
| `properties.tailing.spacingY` | The gap between copies along Y, mm |

### Profile bridges

`file.ext` in `profile.js`. GGEasy cuts a path into pieces by the circles of the bridges, and the script decides how to go along them. A piece is a number: its length and its lines are taken by it.

<!-- script-api: Bridges, chain: Chain, piece: Piece, hump: Hump -->
| | |
|---|---|
| `ext.hasBridges` | The toolpath has bridges |
| `ext.tabTop` | Z of the top of a bridge; 0 — the bridge takes the whole cutting depth |
| `ext.chain(i, j)` | The pieces of path `j` of group `i` in the order of travel: an array |
| `ext.split(id)` | The hump over a bridge: the pieces of the rise, the flat top and the descent |
| `ext.reverse(id)` | The same piece backwards — a new number |
| `ext.perimeter(id)` | The length of a piece, mm |
| `ext.lines(id, perimeter, depth)` | The G-code lines of a piece. If `perimeter` and `depth` are not zero, it descends to `depth` on the way, otherwise it stays at the current depth |
| `chain.startX`, `chain.startY` | The start of the travel |
| `chain.entryX`, `chain.entryY` | The start of the piece after the bridge if a bridge comes first |
| `piece.id` | The number of the piece |
| `piece.bridge` | The piece lies on a bridge |
| `piece.perimeter` | The length of the piece, mm |
| `hump.up` | The number of the rise piece |
| `hump.flat` | The number of the flat top piece; −1 — there is none |
| `hump.down` | The number of the descent piece |
