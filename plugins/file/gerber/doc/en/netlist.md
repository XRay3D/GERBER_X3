# Netlist

Gerber X2 can label every copper object with a net name (the
`%TO.N,<net>*%` attribute). The plugin remembers the net of each object and can:

- show all nets of the file in a list and highlight the selected ones on the
  canvas;
- show in the tooltip of a copper polygon which nets have merged in it, and warn
  about a short circuit.

## Netlist window
<!-- help-widget: Gerber::NetList -->
![The Netlist panel docked in the main window](images/gerber-netlist.png)

Opens with **Show Netlist** in the context menu of the file in the tree. The item
is present only if the file has nets. The list appears in the same panel of
the main window where the operation forms open.

There is one window for the whole program: if you open it for another file, it
switches to that file.

| Item | What it does |
|---|---|
| File name | At the top: the file the list belongs to. The tooltip shows the full path |
| **Filter** | Leaves in the list only the nets whose name contains the typed text, regardless of case. The button in the field clears the filter |
| **Net** | Net name. Click the header to sort |
| **Objects** | How many objects of the file belong to the net |

Selection in the list is also selection on the canvas:

- selected rows select all items of their nets on the canvas, both in the
  **Normal** view and in the **Aperture paths** view;
- everything that was selected on the canvas before is deselected;
- use `Ctrl` and `Shift` to select several nets;
- double-click a row to zoom to the selected nets.

When the file is closed, the list is cleared. When the file is reloaded, the list
is rebuilt.

## Nets and short circuits on the canvas

The copper of the layer on the canvas consists of merged polygons: everything
that touches becomes one polygon. The tooltip of a polygon lists the nets of the
objects that are part of it.

If one polygon contains objects of different nets, the tooltip starts with the
line “⚠ Short circuit:”: the copper of these nets is connected on the board, so
the layer has a short circuit.

Objects with clear polarity and objects without a net are not included in the
tooltip.
