# Command line

```
GGEasy [--opengl=<mode>] [file ...] [command ...]
GGEasy --help
GGEasy --version
```

`--help` (`-h`) prints a short description of the options and script commands, `--version` (`-v`) prints the program version. No window is opened.

## Opening files

Files given on the command line are opened at startup in the same way as with **File → Open...**: Gerber, Excellon or DXF files, or a `*.g2g` project.

```
GGEasy board-F_Cu.gbr board.drl
GGEasy board.g2g
```

## Graphics mode

The `--opengl=<mode>` option sets how the canvas and the 3D view are drawn:

| Mode | Meaning |
|---|---|
| `auto` | Choose automatically (default) |
| `desktop` | Hardware OpenGL of the graphics card |
| `software` | Software OpenGL, drawn by the processor |
| `off` | No OpenGL |

The `GGEASY_OPENGL` environment variable does the same. A mode that you set explicitly is remembered, so you do not need to give it at every start. `--opengl=auto` returns to the automatic choice.

If the program did not survive starting the graphics (for example, the graphics driver crashed), it lowers the mode by itself at the next start: `desktop`/`auto` → `software` → `off`. The chosen mode and the reason are written to the **Logging** window and to the tooltip of the **Open GL** check box in the settings, see [OpenGL](settings.md#opengl).

## Script commands

Script commands are for automated runs and tests without a person at the computer. They are written after the file names, without dashes. The commands run one after another about 15 seconds apart: this is usually enough for the files to load and the toolpaths to be calculated.

| Command | Action |
|---|---|
| `OpenProject=<path>` | Open a `.g2g` project |
| `Post=<name>` | Choose the postprocessor for this run (the post file name without `.js`, for example `grbl`, `linuxcnc`), see [G-code](help:gcode/index.md) |
| `SaveGCode=<folder>` | Write all toolpaths of the project to a folder (created if needed) as `<toolpath name>.<extension>` files |
| `SaveProject=<path>` | Save the project to a file |
| `Quit` | Close the program |

Example: open a project and write its toolpaths with the GRBL postprocessor:

```
GGEasy OpenProject=board.g2g Post=grbl SaveGCode=out Quit
```

When started with script commands, the program does not check for updates. Progress is written to the log as `cli: save …`, `cli: open …`, `cli: save gcode …` lines.

There are also debugging commands for developers (`LoadRecentFile`, `LoadDir`, `Profile`, `PocketOffset` and others): they open the last file or run an operation on everything selected. You do not need them for normal work.

## Environment variables

| Variable | Purpose |
|---|---|
| `GGEASY_OPENGL` | Graphics mode, the same as `--opengl`, see [above](#graphics-mode) |
| `HELP_DIR` | Read the help from the source folder instead of the program — for help authors. The **Reload** button appears in the help window |
| `GGEASY_UPDATE_URL` | Address for the update check — only for testing the feature itself, see [Updates](updates.md) |
