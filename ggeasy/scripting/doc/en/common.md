# Functions of common_gcode.js

Ready functions for [generation scripts](generate.md): the built-in operations are made of them too. This is an ordinary script, you can open and read it.

**Available in:** [G-code generation](generate.md).

**How to get it:** the file is loaded by itself before the script of an operation, and the functions are called by name.

> `common_gcode.js` is taken **from the same folder** as the script of the operation. If you have set a script from a folder of your own and this file is not next to it, you get the error `forEachTile is not defined` instead of a program. Copy the file there.

<!-- script-api: Common -->
| Function | What it does |
|---|---|
| `forEachTile(file, callback, finishCallback)` | Goes through the layout copies: `callback(file, pathss)` is called for each one, `pathss` are its roughing groups. The finishing ones are written right after them by `finishCallback(file, pathss, from)`, by default `finishingTile` |
| `laserTile(file, pathss)` | Laser: every curve is one pass |
| `millingProfileTile(file, pathss, levels)` | Profile: a closed contour is a spiral or a plunge on every pass, an open one goes back and forth |
| `millingPocketTile(file, pathss, levels)` | Pocket: the loops of one group are linked at depth where the link cuts nothing extra |
| `millingRasterTile(file, pathss, levels)` | Raster: every stroke is a pass of its own at every depth |
| `finishingTile(file, pathss, from)` | Finishing pass: the groups starting with `from` |
| `profileGenerate(file)` | A whole operation of the profile kind: a laser or a cutter |
| `depthsOf(depths, i)` | The depths of group `i`: `depths` is one list for all groups or a function of the number |
| `plungeTo(file, depth)` | A plunge on the spot to Z `depth` |
| `appendLines(file, lines)` | Appends an array of lines to the program |

`levels` is a list of depths, `file.getDepths()`, or a function of the group number if the groups have different depths.

## See also

- [File](file.md)
- [Example: your own output](examples.md#your-own-output)
