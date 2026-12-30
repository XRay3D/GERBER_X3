# Settings
<!-- help-widget: SettingsDialog -->

To open the **Settings** window, choose **Service → Settings**. If you open it from the context menu of a marker or a pin on the canvas (the **Settings** item), it opens on the **Utils** tab.

Tabs:

| Tab | What it sets |
|---|---|
| UI | Language, font, theme, canvas, colors — [below](#ui-tab) |
| Utils | Auto-placement of markers and pins — [below](#utils-tab) |
| G-Code | G-code format, postprocessor, scripts — see [G-code](help:gcode/index.md) |
| Gerber X3 | Reading Gerber files — see [Gerber](help:file_gerber/index.md) |
| Excellon | Reading drill files — see [Excellon](help:file_excellon/index.md) |
| DXF | Reading DXF files — see [DXF](help:file_dxf/index.md) |
| STEP | Reading STEP files — see [STEP](help:file_step/index.md) |

The file format tabs are added by plugins, so the set of tabs depends on which plugins are loaded.

Buttons at the bottom:

- **OK** — save the settings and apply them;
- **Cancel** — close the window and restore the previous language, colors and other values;
- **Open Settings Folder** — open in a file manager the folder where the program keeps its files: the tool database `tools.json`, the tools selected in the forms, and so on.

The window remembers its size and the last open tab.

![The UI tab of the Settings window](images/ggeasy-settings-ui.png)

## UI tab
<!-- help-widget: SettingsDialog/tabGui SettingsDialog/groupBox -->

| Field | What it sets |
|---|---|
| Language: | Interface language: English or Русский (Russian). Changes at once. The help is shown in the interface language; pages that do not exist in it are shown in Russian |
| Font Size: | Interface font size, 7…14 points, 8 by default. Changes at once |
| Theme: | **System** — the look of your system; **Light**, **Dark** — the light and dark themes of the program |
| Accent color: | Color of the selection and links in the **Light** and **Dark** themes |

After you change the language and click **OK**, the program reminds you: “The complete translation of the application will take effect after restarting the application.” Some of the text changes only after a restart.

## Viewer
<!-- help-widget: SettingsDialog/gbViewer -->

Settings of the canvas, see [Canvas](view.md).

| Check box | What it does |
|---|---|
| Open GL | Draw the canvas with OpenGL (hardware acceleration). See [below](#opengl) |
| Anti aliasing | Smooth lines and edges on the canvas. Looks better but is slower on large boards |
| Smooth scaling / shearing | Zooming, fitting and wheel scrolling are animated |
| Animated selection for paths | Selected toolpaths are outlined with a moving dashed line |
| New shapes are editable | A newly drawn shape gets its handles at once (the **Editable** check box); otherwise you turn them on by hand. On by default |

### OpenGL
<!-- help-widget: SettingsDialog/chbxOpenGl -->

The check box is available only if the program found at startup that OpenGL works on this computer. The tooltip of the check box shows the graphics mode, the driver and, if acceleration is off, the reason and how to turn it on.

The graphics mode is chosen at startup with the `--opengl` option or the `GGEASY_OPENGL` variable, see [Graphics mode](cli.md#graphics-mode). If the program once failed to start with OpenGL, it switches to a simpler mode by itself the next time.

## Colors
<!-- help-widget: SettingsDialog/gbxColor -->

Colors of objects on the canvas and of syntax highlighting, in groups. The list scrolls. The button with the color sample opens the color picker (with transparency); **Reset** restores the default color.

| Canvas | Where it is used |
|---|---|
| Background | Background of the canvas |
| Grid 0.1 | Fine grid lines |
| Grid 0.5 | Every fifth grid line |
| Grid 1.0 | Every tenth grid line |
| Pin | Pins that are included in the toolpath |
| Home | The **G-Code Home Point** marker |
| Zero | The **G-Code Zero Point** marker |

| Toolpaths | Where it is used |
|---|---|
| ToolPath | Line of tool movement while cutting |
| G0 | Rapid moves (G0) |
| CutArea | Fill of the area that the tool removes, for created toolpaths |

The **Text** groups are for syntax highlighting. It is the same in every window: the [G-code viewer](help:gcode/viewer3d.md), the source text of Gerber and Excellon files, and the [script editor](help:scripting/editor.md). A window that is already open is recolored after you click **OK**.

| Text: G-code, Gerber, drilling | What it highlights |
|---|---|
| G codes | `G` with its number |
| M codes | `M` with its number |
| Tools, apertures (T, D) | `T` and `D` with their numbers |
| X axis, Y axis, Z axis | The letters `X`, `Y`, `Z` and the axis arrows in the 3D view of the G-code |
| Arcs (I, J, K, R) | The letters of the arc center and radius |
| Feed, speed and other words | The other letters with a number: `F`, `S`, `P`, the drill diameter `C` |
| Extended Gerber commands (%) | Everything between the `%` signs, including macros of several lines |

| Text: scripts | What it highlights |
|---|---|
| Keywords | Words of the language: `var`, `if`, `function` |
| Functions | The name of a function where it is declared and called |
| Program functions | What the program provides — `tp`, `file`, `geo`, `build` — and the built-in objects of the language: `Math`, `console` |
| Object fields | The name after a dot and the key in `{ key: value }` |
| Strings | Quoted strings and regular expressions |

| Text: everywhere | What it highlights |
|---|---|
| Numbers | Numbers, including those after the letters in G-code, and `N` line numbers |
| Comments | `;` to the end of the line, `( )` in G-code, `G04` in Gerber, `//` and `/* */` in scripts |

## Utils tab
<!-- help-widget: SettingsDialog/tabUtils -->

![The Utils tab of the Settings window](images/ggeasy-settings-utils.png)

### Auto-placement for pins and markers
<!-- help-widget: SettingsDialog/groupBox_5 -->

Where to put the markers and pins when you use **Service → Autoplace All Refpoints** or double-click a marker. The offsets are measured from the work area, that is, the bounding box of the selected objects.

| Row | X offset, Y offset | Place |
|---|---|---|
| Zero: | Offset of the **G-Code Zero Point** marker from the chosen point, −1000…1000 mm | A corner of the work area or its center: **Top Left**, **Top Right**, **Bottom Left**, **Bottom Right**, **Center**; **Always Zero** — the origin of the canvas, whatever the work area is |
| Home: | Offset of the **G-Code Home Point** marker, −1000…1000 mm | The same |
| Pins: | Distance of the pins outward from the corners of the work area, −1000…1000 mm | — the pins are always placed at the four corners |

If the pin offset is negative and would take the pins past the center of the board, they stop at the center line.

### Marker size
<!-- help-widget: SettingsDialog/chbxScaleHZMarkers SettingsDialog/chbxScalePinMarkers -->

| Check box | What it does |
|---|---|
| Scale Home/Zero Markers | On — the **G-Code Home Point** and **G-Code Zero Point** markers have the same size on the screen at any zoom. Off — they have a fixed size on the board and grow and shrink with it |
| Scale Pin Markers | The same for the pins |
