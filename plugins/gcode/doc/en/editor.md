# Script editor
<!-- help-widget: ScriptEditor -->

One window for all the scripts of the program: [toolpath scripts](help:gctoolpath/scripting.md), [postprocessors](posts.md), [hooks](hooks.md), [generation scripts](scripts.md) and [shapes](help:shscript/api.md). It suggests what is available at this place of the script and shows an error without waiting for a run.

To open it, choose **Service → Script Editor**. The button with a pencil next to a list of scripts opens the window at the chosen one:

- in the [Scripted Toolpath](help:gctoolpath/index.md#script) form;
- in the editor of a [script shape](help:shscript/index.md#editor);
- in the [hook](hooks.md#in-the-operation-form) row of any operation;
- in the [G-code settings](settings.md), next to the postprocessor and to the script of each operation. While the settings are open, you can use the editor on top of them.

<!-- снимок: gcode-editor.png -- окно редактора скриптов со списком подсказок -->

## List of scripts
<!-- help-widget: ScriptEditor/scripts -->

On the left are all the scripts from the [scripts folder](scripts.md#where-they-are) by kind. A click opens a script on the right. You can keep any number of them open: each has its own changes, place in the text and undo history.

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
| **Open the Folder** | The folder of this script in the file manager |
| **Help on These Scripts** | The page about the kind of scripts that is open |

When you close the window, it asks about the scripts that are not saved. If another program has changed an open file, it is reread, and if it has unsaved changes, the editor asks what to keep.

## Suggestions

The list appears by itself after a dot and from the second letter of a name, and on `Ctrl+Space` anywhere. To the right of a name is the type of the value, and next to the list are the signature and the explanation from this help. `Enter` or `Tab` inserts the chosen one, `Esc` closes the list.

Only what exists at this place is offered:

- after `tp.source().offset(d).` — the region steps, and after `.contours().` — the line steps;
- after `p.` and `ctx.options.` — the options declared by the same script;
- inside `options`, `params` and `post` — the fields of the description that are not there yet;
- without a dot — the variables and functions visible at this place, what the program gives, the functions of `common_gcode.js` and the language itself.

After an opening bracket the signature of the function is shown above the line, with the parameter you are typing in bold. To show it again, press `Ctrl+Shift+Space`. Hold the mouse over a name to see its explanation.

The editor finds out the type of a value from the text of the script, without running it. Where the text does not tell the type, there are no suggestions after the dot.

## Errors

A syntax error is underlined as soon as you stop typing. Its line number and message are shown below the text; a click on the number goes to the line. After saving, the same place shows what the check of the file has found: for example, that a toolpath script has no `build` function.

## Editing

| Keys | What they do |
|---|---|
| `Tab`, `Shift+Tab` | Move the selected lines right and left |
| `Ctrl+/` | Comment the lines out or back in |
| `Ctrl+wheel`, `Ctrl+0` | The font size and the default font size |

Closing brackets and quotes are added for you, and a new line keeps the indent. The highlighting colors are in the [settings](help:ggeasy/settings.md).
