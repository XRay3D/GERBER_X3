# G-code postprocessors

A file `<id>.js` in this folder describes the *dialect* of a CNC controller: how
words and arcs are written, what the header and the footer look like. The list in
*Settings -> G-Code -> Postprocessor* is built from this folder, `generic.js` is
the default.

How to write one, the fields of `post` and `ctx` and an example are in the help
of GGEasy: *Scripting* -> *Postprocessor*. F1 in the script editor opens the page
about the word under the cursor.
