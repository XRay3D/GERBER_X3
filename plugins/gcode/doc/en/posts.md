# Postprocessors

A postprocessor (post) describes the G-code dialect of a particular CNC controller: how words are written, how arcs are expressed, what goes into the header and footer of the program, and which commands turn on the spindle or the laser. The post does not decide what to cut and in what order: that is the job of the operation. The post only chooses the words.

You choose the post in **Service → Settings**, the **G-Code** tab → **Common Settings**, the **Postprocessor (CNC controller dialect):** list. The description of the post and the file extension are shown below the list. The selected post applies to all toolpaths in the project: after **OK** their G-code text is built again.

![List of postprocessors in the settings](images/gcode-post.png)

## Postprocessor options
<!-- help-widget: SettingsDialog/grbxPostOptions -->

A post can have its own options — things that depend on the machine, not on the controller: whether there is coolant, whether the spindle needs a pause to start, whether drilling is written with cycles. They are shown in the **Postprocessor options** group below the description of the post. A post without options has no such group.

The options form a tree with two columns, **Option** and **Value**. Its rows and groups are up to the post: the program builds the tree from the description the post gives.

- A click on a row opens the value field: a number, a list of choices or several lines of text. A number and a text are accepted with **Enter** or **Tab** and when you go to another row, a choice from the list — at once.
- A checkbox is toggled by a click on it or on its label.
- A value that differs from the default of the post is shown in bold.
- The tooltip of a row shows the explanation, if the post gives one, and the name of the option. The value comes to the post and is written in the `post` command under this name.

Each post has its own values, and they are remembered with the other settings. After **OK** the G-code text of all toolpaths is built again.

Of the built-in posts, [grblHAL](#grblhal) has options. You can give options to [your own post](help:scripting/postprocessor.md#options-of-a-post) too. In a [command line script](help:ggeasy/cli.md#script-commands) the post and its options are set by the `post` command.

## Built-in posts

| In the list | CNC controller | Extension | Comments | Arcs | Line numbers |
|---|---|---|---|---|---|
| Generic ISO | Plain ISO G-code, the default | `tap` | `;` | I/J | — |
| grbl 1.1 | grbl 1.1 (Arduino, CNC and laser) | `nc` | `;` | I/J | — |
| grblHAL | grblHAL (32-bit grbl) | `nc` | `;` | I/J | — |
| FluidNC | FluidNC (ESP32, grbl-compatible) | `nc` | `;` | I/J | — |
| LinuxCNC | LinuxCNC (RS274NGC) | `ngc` | `( )` | I/J | — |
| Mach3 | Mach3 | `tap` | `( )` | I/J | N10, N20… |
| Mach4 | Mach4 | `tap` | `( )` | I/J | N10, N20… |
| UCCNC | UCCNC (UC100/UC300/UC400) | `tap` | `( )` | I/J | N10, N20… |
| PlanetCNC | PlanetCNC TNG | `nc` | `( )` | I/J | — |
| Smoothieware | Smoothieboard | `gcode` | `;` | I/J | — |
| RepRapFirmware (Duet) | RepRapFirmware 3 | `gcode` | `;` | I/J | — |
| Marlin (3D printer) | Marlin | `gcode` | `;` | I/J | — |
| Klipper (3D printer) | Klipper | `gcode` | `;` | G1 chords | — |
| Fanuc | Fanuc 0i/30i and compatibles | `nc` | `( )` | I/J | N10, N20… |
| Haas | Haas NGC | `nc` | `( )` | I/J | N10, N20… |
| Siemens Sinumerik | Sinumerik 802D/828D/840D | `mpf` | `;` | I/J | N10, N20… |
| Heidenhain ISO | Heidenhain TNC in ISO mode | `i` | `;` | R | N10, N20… |

For details, see the description of the post below the list. For example:

- **Marlin**: G2/G3 arcs need ARC_SUPPORT (on by default); the laser power S is 0–255 by default, so set the spindle speed of the tool to match.
- **Klipper**: arcs are written as chords, because G2/G3 need `[gcode_arcs]` in `printer.cfg`; the M3/M4/M5 commands have to be defined as macros in `printer.cfg`.
- **grbl 1.1**: M3 is constant laser power, M4 is dynamic, S is the power (`$30` sets the maximum).
- **grblHAL**: drilling cycles, turns of a helix in one line, coolant and the rest by options, see [below](#grblhal).

> The Fanuc, Haas, Sinumerik and Heidenhain ISO posts are reasonable templates, not tested posts. Check the header and footer against your machine before you run a program.

## grblHAL

The grblHAL post uses what grbl 1.1 does not have. Its header starts by resetting the modes that the previous program or commands from the console could have left: `G40 G49 G80 G91.1` — no cutter radius and tool length compensation, no cycle, I and J relative to the start of the arc.

| Option | Default | What it does |
|---|---|---|
| **Controller features** | | |
| **Drilling cycles G81, G73** | on | [Drilling](help:gcdrill/index.md) is written with cycles: a hole in one pass — `G81`, several passes with a short retract — `G73`. The first hole is a line with all the words of the cycle, each next one is only `X Y`, and `G80` ends the cycle |
| **Turns of a helix in one line** | on | A turn of a spiral plunge is one `G2`/`G3` line, and several turns of a [thread](help:gcthread/index.md) are one line with the `P` word, the number of turns |
| **Spindle** | | |
| **Rotation** | `M3` | `M3` or `M4` |
| **Pause for the start, s** | 0 | `G4 P…` after the spindle is turned on, up to 60 s |
| **Coolant and air assist** | | |
| **Coolant (mill)** | no | `M7`, `M8` or both after the spindle is turned on, and `M9` in the footer |
| **Air assist (laser)** | no | `M7` or `M8` in the header of a laser program, and `M9` in the footer |
| **Program** | | |
| **Work offset** | no | `G54`…`G59.3` in the header |
| **Tool change T… M6** | off | `T<number> M6` in the header of a milling program; the number is taken from the tool database. Tool change has to be set up in the controller itself |
| **Parking at the end** | no | `G28` or `G30`: first up along Z, then along X and Y |
| **Lines at the start**, **Lines at the end** | empty | Your own lines: in the header before the spindle is turned on, and in the footer before `M2` |

What you should know about the cycles and the turns:

- A cycle is written with the `G98` return: between the holes the drill moves at **Clearance Z**, as it does without cycles. The rapid approach goes down to **Plunge Z** (the `R` word).
- In `G73` grblHAL sets the retract height itself, with the `$28` setting, usually 0.1 mm.
- If the full retract of the drill between passes is chosen in the [drilling](help:gcdrill/index.md) settings, no cycle is used: the holes are written with ordinary `G0` and `G1`. The `G83` cycle does not suit here — after each retract grblHAL returns the drill into the hole at the working feed, not rapidly.
- A line with `P` is written only when there is no [skew correction](settings.md#machine-axes-skew): with the correction a turn is not a circle.
- The [G-code viewer](viewer3d.md) understands both the cycles and `P`.

The post does not use the other things grblHAL can do:

| grblHAL feature | Why it is not used |
|---|---|
| Splines `G5`, `G5.1` | The toolpaths consist of lines and arcs, and `G1`–`G3` render them exactly. About the skew, see below |
| Cycles `G82`, `G85`, `G86`, `G89`, the `G99` return | The operations set no dwell at the bottom and no boring |
| `G33`, `G76`, `G95`, `G96`/`G97`, `G7`/`G8` | Lathe modes: threading with a cutter, feed per revolution, constant surface speed. GGEasy cuts a thread with a thread mill along a helix |
| Probe `G38.x`, tool length `G43`, `G43.1` | Measuring is the job of the operator and of the machine control program, not of a finished G-code program |
| Scaling `G50`/`G51`, feed `G93`, offsets `G92` and `G10` | The coordinates and the feeds in the program are already final |
| Macros `G65`, outputs `M62`–`M68` | Write your own commands into **Lines at the start** and **Lines at the end** |

### Axes skew with arcs, not splines

With the [skew correction](settings.md#machine-axes-skew) a circle becomes slightly elongated, and one arc cannot describe it. The `G5` spline does not help here: in grblHAL it works only in the XY plane and allows no motion along Z, so neither a spiral plunge nor the turns of a thread can be written with it. So an elongated arc is written as several `G2`/`G3` arcs with a deviation of at most 0.005 mm — the same way for every post. grblHAL has no skew correction of its own.

## What GGEasy writes itself

Whatever the post, GGEasy always writes:

- a rise to **Safe Z** right after the header;
- all moves along the toolpath;
- for milling, a rise to **Safe Z** before the footer; for a laser, switching the beam off and moving to the **Home** point.

The heights are set in the [G-code properties](properties.md#g0-properties).

Arcs that the operation script writes itself (the turns of a [thread](help:gcthread/index.md)) also follow the post: with I and J, with R, or as chords. For a thread with R or chords, one turn takes several lines, and the descent is spread evenly over them.

## Where the posts are

The posts are the files `posts/<name>.js` in the [scripts folder](help:scripting/index.md#where-the-scripts-are). The settings store the file name without `.js`, and the list shows the name from inside the file. The **Open scripts folder** button in the settings opens the folder.

The list is rebuilt each time you open the settings window, so to add a post, just put a file in the folder. **Generic ISO** is always first.

GGEasy updates the built-in posts [by the same rules](help:scripting/index.md#where-the-scripts-are) as the scripts: your edits are not lost. The [script editor](help:scripting/editor.md) restores an original post.

GGEasy reads a post file again if it has changed on disk: your edits take effect the next time the G-code text is rebuilt, without a restart.

## Your own postprocessor

If there is no built-in post for your machine, the easiest way is to edit a copy of a similar one. How a post is structured, what it receives and how to declare options of its own is described in the “Scripting” section: [Postprocessor](help:scripting/postprocessor.md).
