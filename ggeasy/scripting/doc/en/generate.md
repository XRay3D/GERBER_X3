# G-code generation

GGEasy itself calculates the toolpath, that is, the geometry of the passes. A generation script turns it into G-code text. The script decides how to follow the toolpath: whether to go down in a spiral or straight, how many depth passes to make, how to pass over bridges. The [postprocessor](postprocessor.md) chooses the G-code words.

Usually you do not need to touch these scripts: the built-in ones cover all operations. This page is for those who want to change how they work.

## Script structure

A script declares the function `generate(file)`. Everything it needs comes from the [`file`](file.md) object.

```js
function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    forEachTile(file, function (file, pathss) {
        millingProfileTile(file, pathss, file.getDepths());
    });
}
```

`forEachTile`, `laserTile` and `millingProfileTile` are [ready functions](common.md) of `common_gcode.js`. It is loaded by itself before the script of an operation.

An output of your own is made of four calls: `file.startPath()` — the approach, `plungeTo()` — the plunge, `file.pathLines(path)` — the lines of the path, `file.endPath()` — the exit. The full text is in the [example](examples.md#your-own-output).

## Paths

`file.getToolPaths()` gives groups of [paths](path.md) — plain objects `{ closed, points }`. A path can be changed, reversed, cut, or built anew with [`geo`](geo.md): `file.pathLines()` writes any of them, with the arcs of the post and the [skew compensation](help:gcode/settings.md#machine-axes-skew).

- [Start a contour at another point](examples.md#changing-a-path-before-output)
- [Go around a clamp](examples.md#going-around-a-clamp)

## Options

The script of any operation can declare settings of its own in the [`options`](option.md) list, the same as in postprocessors and toolpath scripts. The program shows them in the settings, on the tab of this operation, and gives the values in `file.options`:

```js
var options = [
    { name: "dwell", type: "number", min: 0, max: 10, step: 0.1, decimals: 1, default: 0,
      label: { en: "Dwell before cutting, s", ru: "Пауза перед резом, с" } },
];

function generate(file) {
    if (file.options.dwell > 0)
        file.addLine("G4 P" + file.options.dwell);
    forEachTile(file, function (file, pathss) {
        millingProfileTile(file, pathss, file.getDepths());
    });
}
```

- Each operation has its own values, even if they share one script.
- After **OK** in the settings the G-code of this operation is built again.
- Options needed by all the operations are declared in `common_gcode.js`: they appear on every tab before the options of the script itself.
- In a command line script an option is set by the [`gcode-script`](help:ggeasy/cli.md#general-commands) command.

The milling sequence of a profile is an option too, `order` in `profile.js`, but the paths are laid out by the calculation, not by the script: the value acts on the toolpaths created after the change. If your own profile script has no such option, the contours go by nesting level.

## Where they are

The file of an operation is in the [scripts folder](index.md#where-the-scripts-are) itself:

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

Your own script is set in the settings: **Service → Settings**, the **G-Code** tab, the tab of the operation, the **G-code generation script:** field. See [G-code settings](help:gcode/settings.md#operation-tabs).

> `common_gcode.js` is looked for only next to the script. If you keep a script in a folder of your own, copy this file there too, otherwise there will be no G-code: `forEachTile is not defined`.

## When the script runs

The script is read again each time the G-code text is rebuilt: when you create or save a toolpath, change its side or confirm the G-code properties. Your edits take effect without restarting GGEasy.

## Finishing pass

`forEachTile(file, callback)` passes only the roughing groups to your function and writes the [finishing ones](help:gcode/form.md#finishing-pass) itself right after them. To write them differently, pass your own function `(file, pathss, from)` as the third parameter.

## Errors

There is no fallback generator. If the script fails, the G-code text is replaced by one line, a comment with the reason:

| Comment in the program | Reason |
|---|---|
| `ERROR: no G-code script for …` | There is no script file at the specified path |
| `ERROR: <file>.js:<line>: …` | An error in the script or a refusal by the operation, for example when a bridge does not touch the toolpath. A script without a `generate` function also ends up here |
| `ERROR: … is gone, use …` | The script was written for version 1.0.1 or earlier, see [Renamed items](renames.md) |

The same error is written to the program log. You cannot save such a program: the message “Error in the G-code script:” appears with the reason. If several toolpaths are being saved to one file, an error in one of them stops the whole file from being written.

## See also

- [File](file.md), [functions of common_gcode.js](common.md), [Bridges](bridges.md)
- [Examples](examples.md)
- [Debugging](editor.md#debugging) in the script editor
