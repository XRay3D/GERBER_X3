# Tool database
<!-- help-widget: ToolDatabase -->

The tool database stores end mills, drills, engravers, thread mills and lasers with their dimensions and cutting data. Operations take a tool from the database, build toolpaths from its parameters, and write its feed rates and spindle speed to the G-code program.

The **Tool Database** window opens:

- from **Service → Tool Base** in the main window, to edit the database;
- with the **Select** button in an operation form, to choose a tool, see [Choosing a tool in forms](selector.md);
- when you choose a tool in the [Drilling](help:gcdrill/index.md) and [Thread](help:gcthread/index.md) operations, and when you create a toolpath for the pins.

![The Tool Database window](images/tooldatabase-window.png)

## The window

The tool tree is on the left, the parameters of the selected tool or group are on the right (see [Tool parameters](tool.md)), and the buttons are at the bottom.

An asterisk in the window title means that parameters in the form have been changed but not applied yet.

## Tool tree
<!-- help-widget: ToolDatabase/treeView -->

| Column | Contents |
|---|---|
| Name | The tool type icon (a folder icon for a group) and the name |
| Note | The note for the tool or group |
| Id | The number of the tool in the database. Groups have no number |

- **Groups** are folders that keep the database tidy: for example, one per tool type or per machine. Groups can be nested.
- **Dragging** with the mouse moves a tool or group to another group or another place.
- The name and the note are edited in the form on the right, not in the tree itself.

## Buttons

| Button | Action |
|---|---|
| New Tool | Adds a tool named “New Tool N” to the selected group or to the group of the selected tool. A new tool is an end mill with default parameters |
| New Group | Adds a group named “New Group” inside the selected group or next to the selected tool |
| Copy | Adds a copy of the selected tool below it, with a new number. Not available for groups |
| Delete | Deletes the selected tool, or the selected group with everything in it, after a confirmation |
| OK | Saves the database and closes the window; if the window was opened to choose a tool, chooses the selected one |
| Cancel | Closes the window without choosing a tool and discards all changes to the database |

**When the window is opened to choose a tool**, the **OK** button is available only for a tool of a suitable type: for example, the pocket form accepts end mills, engravers and lasers, but not drills. Double-clicking a suitable tool chooses it and closes the window. If a required parameter of the tool is not filled in (zero diameter, zero feed rate and so on), the program shows the “Invalid tool” message and lists what is wrong.

When the window is opened from the menu, **OK** is always available.

## How the database is saved

- Parameter changes go into the database when you press the **Apply** button below the form (or the `Enter` key).
- The database is written to its file only when you press **OK**. **Cancel**, `Esc` or closing the window undoes everything you have changed since the window was opened: edited parameters and added, deleted or moved tools. If there were any changes, including ones not yet applied in the form, the program asks “Discard changes to the tool database?”.
- The database file is `tools.json` in the program settings folder (**Service → Settings → Open Settings Folder**). If it does not exist, the first start uses `tools.json` from the program folder.
- If the database file is damaged, the program sets it aside under the name `tools.json.broken-<date>-<time>` and uses the database from the program folder, or starts with an empty one if there is none. A message about this is written to the log.

Existing toolpaths remember the tool they were created with. Changing a tool in the database does not affect them until you create them again.
