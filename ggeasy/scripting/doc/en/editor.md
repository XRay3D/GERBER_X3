# Script editor
<!-- help-widget: ScriptEditor -->

One window for all the scripts of the program: [toolpath scripts](toolpaths.md), [postprocessors](postprocessor.md), [hooks](hooks.md), [generation scripts](generate.md) and [shapes](shapes.md). It suggests what is available at this place of the script, shows an error without waiting for a run, and lets you [stop the script](#debugging) at any line.

To open it, choose **Service → Script Editor**. The button with a pencil next to a list of scripts opens the window at the chosen one:

- in the [Scripted Toolpath](help:gctoolpath/index.md#script) form;
- in the editor of a [script shape](help:shscript/index.md#editor);
- in the [hook](hooks.md#in-the-operation-form) row of any operation;
- in the [G-code settings](help:gcode/settings.md), next to the postprocessor and to the script of each operation. While the settings are open, you can use the editor on top of them.

![The script editor with the list of suggestions](images/scripting-editor.png)

## List of scripts
<!-- help-widget: ScriptEditor/scripts -->

On the left are all the scripts from the [scripts folder](index.md#where-the-scripts-are) by kind. A click opens a script on the right. You can keep any number of them open: each has its own changes, place in the text and undo history.

| State | What it means |
|---|---|
| empty | A built-in script, the same as in the program |
| **edited** | A built-in script with your changes |
| **own** | Your own script |
| **not saved** | The changes are only in the window: the program works with the previous file |

## Actions

| Button | What it does |
|---|---|
| **New Script** `Ctrl+N` | Asks for the kind and the name. The script starts with a short sample or, if the **Copy of** checkbox is on, with the text of the open script. The name of a hook is the name of an operation, so it is chosen from a list. The file appears on disk after you save it |
| **Save** `Ctrl+S` | Writes the file and checks it the way the program does when it runs it. Forms and shapes reread the script themselves, and after a post or a generation script the text of all toolpaths is built again |
| **Restore the Original** | Returns a built-in script to the version that comes with the program. Your version stays in `scripts/backup/<date and time>` |
| **Delete** | Deletes your own script. A copy stays in the same place |
| **Find and Replace** `Ctrl+F` | The search bar below the text. `F3` and `Shift+F3` go to the next and the previous match |
| **Format** `Ctrl+Shift+I` | Straightens [indents and spaces](#formatting) |
| **Open the Folder** | The folder of this script in the file manager |
| **Help on These Scripts** | The page about the kind of scripts that is open |

When you close the window, it asks about the scripts that are not saved. If another program has changed an open file, it is reread, and if it has unsaved changes, the editor asks what to keep.

## Suggestions

The list appears by itself after a dot and from the second letter of a name, and on `Ctrl+Space` anywhere. To the right of a name is the type of the value, and next to the list are the signature and the explanation from this help. `Enter` or `Tab` inserts the chosen one, `Esc` closes the list.

Only what exists at this place is offered:

- after `tp.source().offset(d).` — the region steps, and after `.contours().` — the line steps;
- after `p.` and `ctx.options.` — the options declared by the same script;
- inside `options` and `post` — the fields of the description that are not there yet;
- without a dot — the variables and functions visible at this place, what the program gives, the functions of `common_gcode.js` and the language itself.

After an opening bracket the signature of the function is shown above the line, with the parameter you are typing in bold. To show it again, press `Ctrl+Shift+Space`. Hold the mouse over a name to see its explanation. `F1` opens the help page about what the cursor is on: a class, a function or a field.

The editor finds out the type of a value from the text of the script, without running it. Where the text does not tell the type, there are no suggestions after the dot.

## Errors

A syntax error is underlined as soon as you stop typing. Its line number and message are shown below the text; a click on the number goes to the line. After saving, the same place shows what the check of the file has found: for example, that a toolpath script has no `build` function.

## Debugging
<!-- help-widget: ScriptEditor/scriptValues -->
<!-- help-widget: ScriptEditor/scriptStack -->
<!-- help-widget: ScriptEditor/scriptConsole -->
<!-- help-widget: ScriptEditor/scriptExpression -->

You can stop a script at a line and see what is going on in it, in a real run with real data.

1. Click to the left of the line number or press `F9`: a red breakpoint appears. The **Debug** mode turns on by itself. If there is nothing to execute at this line — it is a comment or an empty line — the script stops at the nearest line below.
2. Save the file, because the version on the disk is executed, and run the script. A toolpath script or a hook is run by the **Create** or **Update** button of the form. A post, a generation script or a shape is run by the **Run Again** button: it builds the text of all toolpaths again or rebuilds the selected shapes.
3. When the script reaches the breakpoint, the window comes up by itself. The arrow shows the line that has not been executed yet.

![A script stopped by the debugger](images/scripting-debugger.png)

| Button | What it does |
|---|---|
| **Continue** `F5` | Runs up to the next breakpoint |
| **Step Over** `F10` | Executes the line without entering functions |
| **Step Into** `F11` | Enters the function that the line calls |
| **Step Out** `Shift+F11` | Finishes the function and stops where it was called from |
| **Stop** `Shift+F5` | Interrupts the script and turns debugging off. An interrupted calculation gives no toolpath, while the texts of toolpaths and the selected shapes are built again at once, without stops |

While the script stands, you can see below the text:

- **Values** — the variables of this place and of all the enclosing functions. A compound value can be expanded: a region shows its area and bounds, an array shows its items.
- **Calls** — which function has called which. A click on a line shows the place of the call and the variables there.
- **Output** — what the script writes with `console.log(...)`, and errors. Type an expression in the line below it, and `Enter` shows its value at this place: `path.points.length`, `tp.source().area`. The expression is really executed: an assignment changes the variable.

With **Stop on errors** on, the script also stops where an error has happened, before the program reports it. An error that the script itself catches with `try` stops it too.

While a post, a generation script or a shape stands, the other windows of the program do not respond: the program is waiting for the call to end. A toolpath script is calculated separately and does not hold the windows, and the **Cancel** button of the form interrupts it even when it stands. A file cannot be saved while a post or a shape stands: continue or stop the script first.

Closing the window turns debugging off; the breakpoints are kept until you exit the program. Without the debug mode they have no effect. There is no debugger when working [without a window](help:ggeasy/cli.md).

If there are no debugging buttons in the window, the program was built with a version of Qt where the debugger is not available.

## Formatting
<!-- help-widget: ScriptEditor/formatMenu -->

**Format** straightens indents and spaces in the whole script or, if something is selected, only in the selected lines. `Ctrl+Z` takes it all back in one step. The menu next to the button has **Format When Saving**: saving then does it by itself.

| Before | After |
|---|---|
| `if(a){b=c*-1}` | `if (a) { b = c * -1 }` |
| `f ( a,b )[ 0 ]` | `f(a, b)[0]` |

- An indent is four spaces for each bracket and for the body of an `if`, `for` or `else` without braces. Tabs become spaces.
- Only spaces change. Lines are not wrapped or joined, and semicolons and braces are not added, so the script works exactly as before.
- The continuation of a long line keeps its shift from the start of that line. Columns aligned in neighboring lines stay columns: `=` signs, values after a colon, comments at the ends of lines.
- Several empty lines in a row become one.
- Text in quotes and in `` `…` `` does not change.

If the script has a syntax error, it stays as it is, and the error is shown under the text.

## Editing

| Keys | What they do |
|---|---|
| `Tab`, `Shift+Tab` | Move the selected lines right and left |
| `Ctrl+/` | Comment the lines out or back in |
| `Ctrl+wheel`, `Ctrl+0` | The font size and the default font size |

Closing brackets and quotes are added for you, and a new line keeps the indent. Keywords, functions, object fields, names of the program, strings and numbers have different colors; change them in the [settings](help:ggeasy/settings.md#colors).
