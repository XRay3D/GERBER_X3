# Script
<!-- help-widget: ShScript::Editor -->

A scripted shape is built by a JavaScript program: the script gets parameters and draws contours. This is the way to make parts that are hard to draw by hand: gears, sprockets, flanges with holes around a circle. Three scripts are included, and you can write your own, see [Writing a script](help:scripting/shapes.md).

The button on the **Graphics Items** toolbar is **Script**. In the project tree the shape is labeled with the script file name without `.js`, for example “gear”; until a script is chosen, it is “Script”. For what all shapes have in common, see [Shapes: general](help:shape/index.md).

## Drawing

1. Press **Script** on the **Graphics Items** toolbar.
2. In the editor, choose a script in the **Script:** list and set its parameters if you want.
3. Click the canvas: the shape appears and follows the cursor.
4. Click again to put the shape in place.

The shape has one handle, the red one in the center. This is the origin of the script: the script builds the shape around the point (0, 0), and the program moves it to the center. Dragging the handle moves the shape. The handle is visible on a selected editable shape, see [Editing shapes](help:shape/editing.md#editable-shapes).

Operations use the closed contours of a script as areas and the open ones as lines.

## Editor
![The script editor panel](images/shscript-editor.png)

| Item | What it does |
|---|---|
| **Script:** | List of scripts from the [scripts folder](#scripts-folder). Choosing one changes the script of the selected shapes and sets the script for new ones |
| **Edit the script** (button) | Opens the script in the [script editor](help:scripting/editor.md) |
| **Reload scripts** (button) | Updates the list and rereads all loaded scripts from disk |
| **Open scripts folder** (button) | Opens the scripts folder in the file manager |
| Red line | Script error of the selected shape: the script name and the error text. The line is shown only when there is an error |
| **Center** | X and Y coordinates of the shape center, mm, ±10,000 |
| Parameter rows | One row for each script parameter, in the order they are declared. The script sets the label and limits; the explanation and the name of the parameter are in the tooltip of the label. A yes-or-no parameter is a checkbox |

A new value is applied to all selected shapes at once. If the selected shapes use different scripts, the parameter rows are taken from the first of them.

The **Apply**, **Add New** and **Close** buttons are described in [Shapes: general](help:shape/index.md#editor-buttons).

### Parameter values

- The program remembers the last entered parameter values separately for each script, including between runs. A new shape with this script gets these values, not the defaults from the script.
- A shape keeps its own values in the project. When a project is opened, they take priority over the remembered ones.
- When you change the script of a shape, its parameters are taken from the values remembered for the new script; those that have not been remembered are taken from the script defaults.

## Scripts folder

Scripts are `*.js` files in `shapes` in the [scripts folder](help:scripting/index.md#where-the-scripts-are). The **Open scripts folder** button opens this very folder. The [built-in scripts](#built-in-scripts) are there too; you can edit them or copy them as a starting point.

The program watches the folder and the files: a new file appears in the list, and a changed script is reread and its shapes are rebuilt automatically. If this does not happen, press **Reload scripts**.

## Built-in scripts

| Script | What it builds |
|---|---|
| `gear.js` | A spur involute gear with a bore |
| `internal_gear.js` | An internal (ring) gear: teeth on the inner side of the rim, the rim circle on the outside |
| `sprocket.js` | A roller chain sprocket (tooth profile to ISO 606, simplified) with a bore |

### gear.js

| Parameter | Label | Default | Limits |
|---|---|---|---|
| `module` | Module, mm | 2 | 0.1–50 |
| `teeth` | Teeth | 20 | 4–500 |
| `pressureAngle` | Pressure angle, deg | 20 | 10–30 |
| `bore` | Bore diameter, mm | 6 | 0–1000; 0 means no bore |
| `involuteSteps` | Involute segments | 8 | 2–64 |

`involuteSteps` is the number of arcs each tooth flank is divided into: more arcs give a more accurate profile and a longer G-code program.

### internal_gear.js

| Parameter | Label | Default | Limits |
|---|---|---|---|
| `module` | Module, mm | 2 | 0.1–50 |
| `teeth` | Teeth | 40 | 8–500 |
| `pressureAngle` | Pressure angle, deg | 20 | 10–30 |
| `rimWidth` | Rim width beyond root, mm | 18 | 0.5–200 |
| `involuteSteps` | Involute segments | 8 | 2–64 |

`rimWidth` is the thickness of the rim behind the tooth roots. At least four tooth heights (4 × 2.25 × module) is recommended; otherwise the ring warps during machining.

### sprocket.js

| Parameter | Label | Default | Limits |
|---|---|---|---|
| `teeth` | Teeth | 18 | 5–300 |
| `pitch` | Chain pitch, mm | 12.7 | 1–200 |
| `roller` | Roller diameter, mm | 7.75 | 0.5–100 |
| `bore` | Bore diameter, mm | 10 | 0–1000; 0 means no bore |
| `chamfer` | Tip chamfer, mm | 0.5 | 0–50 |

## Errors and limits

If a script did not load or failed, the shape is empty: there is a small cross (2 × 2 mm) in its center, which you can use to select and delete it. The error text is shown as a red line in the editor.

| Message | Cause |
|---|---|
| `<file>.js:N: …` | A JavaScript error in line N |
| `… is gone, use …` | The script uses a name that no longer exists. The message says what to replace it with, and so does the [Renames](help:scripting/renames.md) page |
| `no build(p, sh) function` | The script has no `build` function |
| `cannot open …` | The script file cannot be read |
| `script not found: …` | The script of a shape from the project was not found in the scripts folder |
| `stopped: no result in 3 s` | The script ran for more than 3 seconds and was stopped |
| `more than 200000 paths` | The script added more than 200,000 contours |

- **3 seconds.** A script runs in the main thread of the program, so loading it and each build are limited to three seconds: an endless loop will not hang the program. If a script did not finish in time with certain parameters, the program does not run it again until the parameters are changed or the script is reread.
- **200,000 contours** is the limit for one shape; at the next contour the script is stopped with an error.
- Contours made of a single point are discarded.
