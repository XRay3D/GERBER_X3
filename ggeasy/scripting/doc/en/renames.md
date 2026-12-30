# Renamed items

In version 1.1.0 the names and types became the same in all scripts, and the old ones are gone. This page is for those who have scripts of their own written for 1.0.1 or earlier.

An old script stops with an error that names the new item: `tool.lenght is gone, use tool.length`. A program with such an error is not saved. The program has updated the built-in scripts itself; if you had edited them, the previous file is in `scripts/backup`.

| Before | Now | Where |
|---|---|---|
| `tool.lenght` | `tool.length` | generation, posts |
| `tool.stepover` | `tool.stepOver` | generation, posts |
| `tool.oneTurnCut`, `file.toolOneTurnCut` | `tool.feedPerTurn` | generation, posts |
| `tool.type` as a number | `tool.type` as a string: `"drill"`, `"endMill"`, `"engraver"`, `"laser"`, `"threadMill"` | generation, posts |
| `file.toolDiameter`, `tp.toolDiameter` | `file.tool.diameter`, `tp.tool.diameter` | generation, toolpath scripts, hooks |
| `file.toolLength` | `file.tool.length` | generation |
| `properties.clearence` | `properties.clearance` | generation, posts |
| `properties.tailing` | `properties.tiling` | generation, posts |
| `path[i]`, `path.length` as the number of points | `path.points[i]`, `path.points.length` | generation |
| `path.perimeter` | `path.length`, in millimeters | generation |
| `point.cx`, `point.cy` | `geo.arcCenter(a, b)` | generation |
| `point.type` | `point.bulge` of the previous point | generation |
| `file.savePathLines(i, j, reversed, perimeter, depth)` | `file.pathLines(path, depth)`; backwards — `path.reversed()` | generation |
| `file.fullRetract` | `file.options.retract`, an [option](option.md) of the drilling script, `"full"` or `"short"` | generation |
| `ext.lines(id, perimeter, depth)` | `file.pathLines(path, depth)` | profile bridges |
| `ext.reverse(id)`, `ext.perimeter(id)` | `path.reversed()`, `path.length` | profile bridges |
| `ext.chain(i, j)`, `ext.split(id)` | `ext.chain(path)`, `ext.split(path)`: paths instead of numbers | profile bridges |
| `tp.region(…)`, `tp.lines(…)` | `geo.region(…)`, `geo.lines(…)` | toolpath scripts, hooks |
| `tp.unite`, `tp.subtract`, `tp.intersect` | `geo.unite`, `geo.subtract`, `geo.intersect` | toolpath scripts, hooks |
| `tp.join(bodies)` | `geo.unite(bodies)` | toolpath scripts, hooks |
| `region.union(other)` | `region.unite(other)` | toolpath scripts, hooks |
| `lines.reverse()` | `lines.reversed()` | toolpath scripts, hooks |
| `lines.clip(region, "difference")` | `lines.subtract(region)` | toolpath scripts, hooks |
| `lines.clip(region, "intersection")` | `lines.intersect(region)` | toolpath scripts, hooks |
| `tp.convent` | `tp.direction == "conventional"` | toolpath scripts, hooks |
| `tp.polar`, `tp.bulge`, `tp.deg2rad`, `tp.rad2deg` | `geo.polar`, `geo.bulge`, `geo.deg2rad`, `geo.rad2deg` | toolpath scripts, hooks |
| `sh.polar`, `sh.bulge`, `sh.deg2rad`, `sh.rad2deg` | `geo.polar`, `geo.bulge`, `geo.deg2rad`, `geo.rad2deg` | shapes |
| `var params = { a: { value: 1, description: "A" } }` | `var options = [{ name: "a", type: "number", default: 1, label: "A" }]` | shapes |

## What else has changed

- `tool.diameter` is the diameter **at the depth of cut** everywhere. In generation scripts and posts it used to be the diameter from the database.
- An option of a shape without `min` is limited by zero from below, not by −1,000,000.
- In toolpath scripts and hooks the boolean operations take a path and an array, not only a region.

- The drill retract and the milling sequence of a profile have become [options](generate.md#options) of the `drilling.js` and `profile.js` scripts. What you chose in the settings is kept. In command line scripts write `gcode-script drilling retract=short` instead of `set drill-retract=short`.

## Before and after

```js
// before
for (var j = 0; j < pathss[i].length; j++) {
    var path = pathss[i][j];
    file.startPath(path[0].x, path[0].y);
    appendLines(file, file.savePathLines(i, j, false, path.perimeter, z));
}
```

```js
// after
pathss[i].forEach(function (path) {
    file.startPath(path.points[0].x, path.points[0].y);
    appendLines(file, file.pathLines(path, z));
});
```

## See also

- [All classes](classes.md), [all functions](functions.md)
