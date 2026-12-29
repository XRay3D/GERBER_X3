# Help window
<!-- help-widget: Help::Window -->

The help is made up of sections: the program, each plugin (file formats, operations, shapes) and the tool database have their own. They are all shown in one window, and links lead from section to section.

![Help window](images/ggeasy-help.png)

## How to open it

| How | What opens |
|---|---|
| **Help → GGEasy Help** | The first page of the help |
| `F1` | Help on the control that has the focus: a form field, a list, a window. Works in dialogs too. If there is no help on the control, the first page opens |
| `Shift+F1`, **Help → What's This?** or the **What's This?** button on the toolbar | The “?” pointer, see below |

### The “?” pointer

After `Shift+F1` the cursor turns into a “?”. Click anything:

- a form field, a button or a menu item (menus in the menu bar still open) — opens the topic about it;
- an object on the canvas — opens help on its kind: file format, operation or shape;
- an empty place on the canvas — opens the [Canvas](view.md) page.

`Esc` or the right mouse button cancels the pointer.

There is one help window for the whole program, and it does not block anything: while it is open, you can work in the program as usual and bring the main window in front of the help. Help opened from a dialog stays available while the dialog is open, and the help window stays in place after the dialog is closed. If you close the help window, it is created anew the next time you open it; its size and position are kept. Closing the main window of the program closes the help too.

## Contents

The **Contents** tab on the left is a tree: the sections of the program by group, the pages inside them, and the headings inside the pages. Click to open a page at the right place. As you scroll a page, the current heading is highlighted in the tree.

The **Hide** / **Show** button on the toolbar hides the left part of the window and brings it back.

## Search

The **Search** tab (`Ctrl+F` or the **Search** button). Type words in the **Search the help** box:

- the search finds the topics that contain **all** the words, in any order;
- a phrase in quotes, for example `"work area"`, is searched for as a whole;
- letter case does not matter, and the Russian letters “ё” and “е” are treated as the same;
- words shorter than two letters are ignored.

The results are grouped by help section, with the number of matches in parentheses. Topics with the words in the heading come first, then those with more matches. The tooltip of a result shows a fragment of the text.

- `Enter` in the search box opens the first result.
- Matches are highlighted in yellow on the open page. `F3` goes to the next match, `Shift+F3` to the previous one.

![Searching the help](images/ggeasy-help-search.png)

## Links and navigation

- Links lead to other pages and sections of the help. When the cursor is over a link, its address is shown in the status bar of the window.
- Links to websites open in a browser.
- **Back** (`Alt+Left`) and **Forward** (`Alt+Right`) move through the history, **Start** goes to the first page.
- If a page does not exist, the status bar shows “No such page: …”.

## Toolbar buttons

| Button | Keys | Action |
|---|---|---|
| Hide / Show | — | Hide the contents and search or bring them back |
| Back, Forward | `Alt+Left`, `Alt+Right` | Move through the history |
| Start | — | First page |
| Smaller, Larger | `Ctrl+-`, `Ctrl++` | Text size |
| Search | `Ctrl+F` | Go to the search box |
| PDF | — | Save the open page as a PDF (A4) |
| Reload | `F5` | Read the help from disk again. The button is present only if the help is read from disk (for help authors) |

The window remembers its size, its position and the width of the left part.

## Help language

The help is shown in the interface language (**Service → Settings**, the **Language:** field). Pages that do not exist in this language are shown in Russian.
