# Project

A project is a `*.g2g` file that stores all your work:

- the open board files together with their text, visibility, side, type, color and transform;
- the created toolpaths with the settings they were created with;
- the shapes you have drawn;
- the positions of the **G-Code Zero Point** and **G-Code Home Point** markers and the pins, the work area of the board, and the G-code properties of the project;
- the visible part of the canvas: after opening, the project looks the same as when it was saved.

The project file is text in JSON format. Projects in the old binary format cannot be opened: “The file is not a JSON project (the old binary format is not supported) or is corrupted.”

## Creating, opening, saving

| Action | How |
|---|---|
| New project | **File → New project** (`Ctrl+N`) |
| Open a project | **File → Open...** (`Ctrl+O`), **File → Recent Projects...**, drag a `.g2g` file onto the canvas or give it on the [command line](cli.md) |
| Save | **File → Save project** (`Ctrl+S`) |
| Save under another name | **File → Save project As...** |
| Close | **File → Close project "…"** |

- Before another project is opened, the current one is closed; the program asks about unsaved changes.
- While a new project has no name, the first board file you open gives it one: `<file folder>/<folder name>.g2g`. If such a file already exists, the name is not assigned but only suggested in **Save project As...**, so another project is never silently overwritten.
- Saving is safe: if writing is interrupted, the previous project file stays intact. On an error the program shows “Cannot write file …” with the reason.

## The project did not open completely

If some items of the project could not be read (an item is damaged, there is no plugin for its type, and so on), the program opens what it could read and lists what was skipped in the “The project was not loaded completely” window. The project is then left **without a name**, so an ordinary **Save project** does not overwrite the original file with one that lacks the skipped items. **Save project As...** suggests the name `<name>_copy.g2g`.

If the project file cannot be read at all, the program shows “Project loading error” with the reason, and the project stays empty and unnamed.

## Recent files and projects

The **File** menu has two submenus:

- **Recent Files...** — recently opened board files;
- **Recent Projects...** — projects you have opened or saved.

Each keeps up to 20 entries, the latest at the top. Files that no longer exist on disk are not shown. The **Clear Recent** item clears the list. While a list is empty, its submenu is not shown.

## Files changed on disk
<!-- help-widget: ReloadRequestDialog -->

The program watches the board files that are open in the project. If a file changes on disk, for example because you exported the board from CAD again, the **Files changed on disk** window appears with a list of the changed files:

- **Reload** — read the file into the project again;
- **Skip** — keep the previous version in the project;
- **Reload all**, **Skip all** — the same for all files in the list.

The window does not block your work: you can leave it open, and newly changed files are added to the list. Closing the window is the same as **Skip all**. A reloaded file keeps its visibility in the tree, but changes made to its copper with shapes are lost, see [Editing copper](help:shape/operations.md#editing-copper). If a file could not be read, the program will ask again the next time it changes.

Toolpaths are not reloaded from files: their name is a label in the program, not a path to a file.

![The Files changed on disk window with two files](images/ggeasy-reload.png)
