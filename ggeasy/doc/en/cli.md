# Command line

```
GGEasy [--opengl=<mode>] [file ...]
GGEasy [--batch] [file ...] [-c "<command>" ...] [--script <file>]
GGEasy --help [commands|<command>]
GGEasy --version
```

`--help` (`-h`) prints a short description of the options, `--help commands` lists the [script commands](#script-commands), `--version` (`-v`) prints the program version. No window is opened.

## Opening files

Files given on the command line are opened at startup in the same way as with **File → Open...**: Gerber, Excellon, DXF or STEP files, or a `*.g2g` project.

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

Everything needed to get toolpaths can be done without the window: open files, select items, create a toolpath of any operation, choose the postprocessor and write the files. The commands run one after another: the next one starts when the previous one has finished everything it started — reading the files, calculating the toolpath.

```
GGEasy --batch board-F_Cu.gbr board.drl \
  -c "select board-F_Cu.gbr" \
  -c "profile side=outside tool='V 60' depth=copper" \
  -c "drilling file=board.drl depth=board" \
  -c "save-gcode out post=grblhal"
```

The same from a file, one command per line:

```
GGEasy --batch --script board.txt
```

| Option | What it does |
|---|---|
| `--batch` | Work without a window and exit when the commands are done. The files given on the command line are opened by the first command |
| `-c "<command>"`, `--command` | Run a command. The option can be repeated |
| `--script <file>` | Run the commands from a file, one per line. Empty lines and lines starting with `#` are skipped. `-` instead of the name reads the standard input |
| `--keep-going` | Go on with the other commands after a failed one |
| `--verbose` | Write the log of the program to the standard error output |
| `--help commands` | List of the commands |
| `--help <command>` | Parameters of a command, allowed values and defaults |

Without `--batch` the commands run in the ordinary window, and it stays open: you can look at the result and correct it.

### How a command is written

```
command parameter=value parameter=value ...
```

- A value with spaces is put in quotes, double or single: `tool="V 60"`. The backslash means nothing — in Windows it is a part of paths.
- The first parameter of a command can be written without its name: `open board.gbr`, `select all`, `post grblhal`, `save-gcode out`.
- A parameter marked “can be repeated” in the help can be written several times: `open a.gbr b.gbr`, `tool="mill 2" tool="mill 1"`.
- Parameters that are not given take the standard values — those shown by `--help <command>`, not the last ones used in the window.
- A tool is given by its name or its number in the tool database. The `tools` command prints the list.

### How it ends

The lines `created: <toolpath name>` and `saved: <file>` go to the standard output, error messages go to the standard error output, with the command that failed.

| Exit code | Meaning |
|---|---|
| 0 | All the commands are done |
| 1 | A command failed: no such file, nothing to select, the tool does not fit, the file cannot be written |
| 2 | A command is written incorrectly: no such command, parameter or value |

The first error stops the script. With `--keep-going` the other commands run too, and the exit code is that of the first error.

The program asks the script no questions: everything the window would ask about becomes an error of the command. For example, when the tool does not fit everywhere, no toolpath is created until the command is given `allow-errors=yes`.

The settings of the program and the tool database are read but not changed by a run with a script: what the script chooses (the postprocessor, its options, the tools from its own file) is valid for this run only. Changes made in the window that stays after a script without `--batch` are not saved either. Updates are not checked in such a run.

### General commands

| Command | Action |
|---|---|
| `open <file> ...` | Open Gerber, Excellon, DXF or STEP files, or a `.g2g` project |
| `select <name>` | Select the items of a file on the canvas — toolpaths are made from the selected. `*` and `?` are allowed in the name; `all` — everything, `none` — clear the selection, `shapes` — the drawn shapes. `type=gerber` keeps the files of one kind, `add=yes` keeps the previous selection |
| `view <name> as=areas\|lines` | What of a Gerber, DXF or STEP file is on the canvas: areas (lines take their width) or the bare lines |
| `set parameter=value ...` | [G-code parameters](help:gcode/properties.md) of the project: the heights `safe-z`, `clearance`, `plunge`, the thicknesses `board` and `copper`, `glue`, the work area `area`, the points `home` and `zero`, the layout `steps` and `space` |
| `tools` | Print the tool database: number, kind, diameter, name. `tools file=<tools.json>` takes the tools from another file for this run |
| `post <name>` | Choose the [postprocessor](help:gcode/posts.md) and its options: `post grblhal coolant=M8` |
| `gcode-script <operation>` | [Options of the script](help:scripting/generate.md#options) that writes the G-code of an operation: `gcode-script drilling retract=short`. `file=<path>` takes another script for this run. The order `gcode-script profile order=parts` is set before the `profile` command |
| `save-gcode <folder>` | Write the toolpaths, each to its own file named after the toolpath. `toolpath=<name>` — only these, `post=<name>` — with this postprocessor. A toolpath with an [outdated manual edit](help:gcode/viewer3d.md#editing-the-text) is an error: open the project in the window and decide which text is right |
| `save-project <file.g2g>` | Save the project |
| `list` | Print the files and the toolpaths of the project |
| `quit` | Close the program without questions. With `--batch` it runs at the end by itself |

The work area is needed by the bottom side of the board (it is mirrored about the middle of the area) and by the layout. If the script has not set it, it is taken from all the files before the first toolpath. `home=auto` and `zero=auto` put the points by the work area, as set in the settings.

### Operation commands

Every operation gives its command. Its parameters are the fields of the form of that operation, with the same limits and defaults.

| Command | Operation |
|---|---|
| `profile` | [Profile](help:gcprofile/index.md) |
| `pocket-offset` | [Pocket](help:gcpocketoffset/index.md) |
| `pocket-raster` | [Raster pocket](help:gcpocketraster/index.md) |
| `cross-hatch` | [Crosshatch](help:gchatching/index.md) |
| `voronoi` | [Voronoi](help:gcvoroni/index.md) |
| `thermal` | [Thermal relief](help:gcthermal/index.md) |
| `drilling` | [Drilling](help:gcdrill/index.md) |
| `threading` | [Thread](help:gcthread/index.md) |
| `toolpath` | [Scripted](help:gctoolpath/index.md#from-the-command-line): `script=<file>` and the options declared by the toolpath script |

All of them have `depth` (a number in millimetres, `copper` or `board` — the thickness from the project), `tool`, `name` (the toolpath name) and `allow-errors`. Profile, the pockets, the crosshatch and the scripted toolpath work with the selected items; drilling, thread and thermal relief work with the file named in `file`.

If an operation has a [hook script](help:scripting/hooks.md), the command applies it. `hooks=no` switches it off, `hook-<option>=<value>` sets its option.

Files have their own commands too:

| Command | Action |
|---|---|
| `dxf-layers` | Show and hide the layers of a DXF file (`only`, `show`, `hide`), take layers as areas or lines (`areas`, `lines`). Without parameters prints the layers |
| `step-layers` | Show and hide the views and areas of a STEP model; the parameters are the same as in `dxf-layers` |
| `step-bodies` | Choose the bodies of a STEP assembly from which the views are built (`only`, `show`, `hide`). Without parameters prints the bodies |
| `excellon-format` | Number format of a drill file: `units`, `zeros`, `integer`, `decimal` |

### Script example

```
# board.txt
tools file=tools.json
open board-F_Cu.gbr board-Edge_Cuts.gbr board.drl
set copper=0.035 board=1.5 zero=auto home=auto

select board-F_Cu.gbr
voronoi tool="V 60" depth=0.1 name=isolation

select board-Edge_Cuts.gbr
profile tool="mill 1" side=outside depth=board bridges=4 name=outline

drilling file=board.drl depth=board missing=skip

post grblhal coolant=M8
save-gcode out
save-project board.g2g
```

A bigger example is the `examples/plate` folder in the program archive and in the sources: a plate from a STEP model, machined from both sides, from drilling to threads. Copy the folder to a place you can write to and run `GGEasy --batch --script plate.txt` in it. It needs the [STEP](help:file_step/index.md) module.

### In Windows and macOS

In Windows the program is a windowed one: the `cmd` command line does not wait for it to finish. To wait and get the exit code, start it with `start /wait GGEasy.exe --batch ...`. In macOS the program is called by its full path, see [GGEasy on Mac](macos.md).

## Environment variables

| Variable | Purpose |
|---|---|
| `GGEASY_OPENGL` | Graphics mode, the same as `--opengl`, see [above](#graphics-mode) |
| `HELP_DIR` | Read the help from the source folder instead of the program — for help authors. The **Reload** button appears in the help window |
| `GGEASY_UPDATE_URL` | Address for the update check — only for testing the feature itself, see [Updates](updates.md) |
