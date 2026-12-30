# Scripting

GGEasy is extended with JavaScript: scripts write the G-code text, describe the dialect of a machine, change the built-in operations, and build operations and shapes of your own. This section is all about writing them.

## Which script for what

| You need | Script | What it gets | What it gives back |
|---|---|---|---|
| Your own header, footer, commands, arcs | [Postprocessor](postprocessor.md) | [`ctx`](ctx.md) | lines |
| Another way to plunge, follow a path, retract | [G-code generation](generate.md) | [`file`](file.md) with the finished paths | lines, with `file.addLine` |
| To correct the loops, contours or corners of a built-in operation | [Hook script](hooks.md) | the value of a point, `p`, [`tp`](tp.md) | the same value, changed |
| An operation the program does not have | [Toolpath script](toolpaths.md) | `p`, [`tp`](tp.md) | paths, with `tp.cut` |
| A part with parameters: a gear, a flange | [Shape](shapes.md) | `p`, [`sh`](shape.md) | contours, with `sh.add` |
| To repeat the whole job without clicking | [Command line](help:ggeasy/cli.md) | — | this is not JavaScript but a list of commands |

All kinds are edited in one window, the [script editor](editor.md), with suggestions, checks and a debugger.

The names and types are the same everywhere: [`Tool`](tool.md), [`Path`](path.md), [`Region`](region.md), [`Lines`](lines.md) and the [`geo`](geo.md) object with its boolean operations mean the same thing in any script. The exception is a post: it sees no geometry, only `ctx`.

## Where to start

1. Open **Service → Script Editor** and click **New Script**: it starts with a short working sample.
2. Take a similar [example](examples.md) or a built-in script and change it.
3. Put the cursor on a name you do not know and press `F1`: its description opens.

- [Examples](examples.md): full texts, one for every case
- [All classes](classes.md) and [all functions](functions.md)
- [Renamed items](renames.md): for scripts written for version 1.0.1 and earlier

## Where the scripts are

In the `scripts` folder of the program data, next to the tool database:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\XrSoft\GGEasy\scripts` |
| Linux | `~/.local/share/XrSoft/GGEasy/scripts` |
| macOS | `~/Library/Application Support/XrSoft/GGEasy/scripts` |

To open it, use the **Open scripts folder** button in the [G-code settings](help:gcode/settings.md#common-settings). In version 1.0.1 and earlier, on Windows and Linux the folder was next to the program. If you install the new version over the old one, on its first start GGEasy moves your own scripts and the built-in ones that you edited from there.

| Folder | What is in it |
|---|---|
| `scripts` | [Generation scripts](generate.md#where-they-are), one for each operation, and `common_gcode.js` |
| `scripts/posts` | [Postprocessors](postprocessor.md) |
| `scripts/hooks` | [Hook scripts](hooks.md) |
| `scripts/toolpaths` | [Toolpath scripts](toolpaths.md) |
| `scripts/shapes` | [Shapes](shapes.md) |

When GGEasy starts, it puts the built-in scripts into the folder:

- there is no such file, or you have not changed it — GGEasy writes the current version and skips a file that is already the same;
- you edited the file, and the built-in one is still the same — GGEasy leaves your file alone;
- you edited the file, and a new version of GGEasy has a different one — GGEasy replaces it, saves yours in `scripts/backup/<date and time>` and shows a message with the list. Copy your changes over from there if you still need them.

GGEasy never touches files with other names. So it is better to keep a big change in a file of your own and set it in the settings. It is convenient to edit scripts in the [script editor](editor.md): it suggests what GGEasy provides, shows errors and restores an original script with one button.

## What JavaScript can do here

Scripts run in the JavaScript engine built into Qt: the language, `Math`, `JSON`, `Array` and other standard things. It is not a browser or Node.js: there is no `require`, no `import`, no access to files or the network. `console.log(...)` writes to the log of the program and, while debugging, to the editor window.

The units are millimeters, the angles are degrees, the Y axis points up.
