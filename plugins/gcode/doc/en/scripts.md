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

GGEasy never touches files with other names. So it is better to keep a big change in a file of your own and set it in the settings. To restore an original script, delete the file and restart GGEasy.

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

The script of an operation declares the function `generate(file)`. The `file` object provides:

- `file.tool` — tool parameters, `file.properties` — [G-code properties](properties.md);
- `file.laser`, `file.spiralRamp`, `file.toolDiameter`, etc. — toolpath parameters;
- `file.getDepths()` — the list of pass depths;
- `file.getToolPaths(ox, oy)` — the toolpaths shifted for a layout copy, in groups. The roughing groups come first, followed by the groups of the [finishing pass](form.md#finishing-pass), if it is on;
- `file.finishFrom` — the number of the first finishing group, `file.getFinishDepths()` — the list of depths of the finishing pass;
- `file.startPath(x, y)`, `file.endPath()` — the approach to a toolpath and the exit with a rise;
- `file.linkIsFree(i, x1, y1, x2, y2)` — whether a straight move at depth from point to point cuts nothing extra: the whole strip of the tool lies inside what the toolpaths of group `i` clear. Otherwise a lift is needed;
- `file.drillCycle(points, depths, fullRetract)` — write the holes with the [cycle of the post](posts.md#helix-and-drilling-cycles). Returns `false` if the post has no cycles or declines this case — then the script writes the holes itself;
- `file.arcTurns` — the post accepts several turns of a helix in one line, with the `P` word;
- `file.savePathLines(…)` — the G-code lines of one toolpath;
- `file.addLine(s)`, `file.comment(text)`, `file.g0()`…`file.g3()`, formatting of coordinates;
- `file.ext` — an additional object of the operation, for example the bridges of a profile.

For your own lines, get the coordinates through `file.formatted([...])`, for example `file.formatted([file.g1(), file.fmtX(x), file.fmtY(y)])`. This function removes repeated values, writes arcs as the [post](posts.md) requires (in a script you can write them with I and J for any post) and applies the [axes skew compensation](settings.md#machine-axes-skew). A line that the script puts together itself and passes directly to `file.addLine()` is not compensated.

The full list with explanations is at the start of the file `common_gcode.js`. The same file has ready-made functions: going through the layout copies (`forEachTile`), a laser pass, a profile with a spiral ramp, a pocket, a raster.

`forEachTile(file, callback)` passes only the roughing groups to the function of the operation, and writes the finishing groups itself right after them. So an operation script written for an earlier version gets the finishing pass without any changes. To write it differently, pass your own function `(file, pathss, from)` as the third parameter.

If files from an earlier version are still in the `scripts` folder, the finishing pass is written like ordinary toolpaths, in depth steps. GGEasy before 0.9.15 did not update them by itself. Delete `common_gcode.js` and `profile.js` and restart GGEasy: the new ones will be unpacked.
