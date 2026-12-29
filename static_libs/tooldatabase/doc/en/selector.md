# Choosing a tool in forms
<!-- help-widget: ToolSelectorForm -->

In operation forms (pocket, crosshatch and others) you choose the tool in the **Tool:** row. If a form uses several tools, the rows are labeled **Tool 2:**, **Tool 3:** and so on.

![The tool row in an operation form](images/tooldatabase-selector.png)

The row shows the type icon and the name of the chosen tool. The tooltip of the row shows its **Note**.

A red **Tool:** label means that the tool is not in the database: it was deleted from it or never selected. You can still use it for a calculation, because the form keeps its own copy of the parameters.

| Button | Action |
|---|---|
| Select | Opens the **Tool Database** window to choose a tool. End mills, engravers and lasers are suitable. Select a tool and press **OK**, or double-click it, see [Tool database](index.md) |
| Edit | Opens the **Local Tool Edit** window with the parameters of the chosen tool, see below |

Each form remembers its own tool, and the tool stays chosen the next time you start the program.

The help page of each operation, for example [Pocket](help:gcpocketoffset/index.md) or [Crosshatch](help:gchatching/index.md), explains which tools suit it and how it uses their parameters.

## Local Tool Edit
<!-- help-widget: ToolEditDialog -->

The **Local Tool Edit** window changes the tool parameters **for this form only**: the tool database is not changed, and the edited tool is no longer linked to its database entry.

The fields are the same as in the database, see [Tool parameters](tool.md). The tool type cannot be changed here. **OK** accepts the changes if all the required fields are filled in; otherwise the fields with a zero value blink and the window stays open.

![The Local Tool Edit window](images/tooldatabase-localedit.png)
