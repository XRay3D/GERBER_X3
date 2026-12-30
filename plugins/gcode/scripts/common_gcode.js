// Common utilities shared by all GCode generation scripts.
// Loaded automatically before the plugin script (see GCode::File::runJsScript).
//
// What the script gets is described in the help, "Scripts". In short, the `file`
// object (GCode::GcFileProxy):
//   file.tool         - tool (type, diameter at the depth of cut, length, stepOver, ...)
//   file.properties   - project properties (GCode::Properties form) as one object:
//                       safeZ, clearance, plunge, boardThickness, copperThickness, glue,
//                       tiling{spacingX, spacingY, stepsX, stepsY},
//                       workRect{x, y, width, height}, home{x, y}, zero{x, y}, pins[]
//   file.laser, file.spiralRamp, file.notTile, ...
//   file.getDepths(), file.getToolPaths(ox, oy) - groups of paths {closed, points[], length}
//   file.pathLines(path) - lines of a path at the current depth,
//   file.pathLines(path, depth) - the same, ramping down to the depth along the path
//   file.finishFrom, file.getFinishDepths() - finishing pass: first group and levels
//   file.linkIsFree(i, x1, y1, x2, y2) - a straight move at depth cuts nothing extra
//   file.drillCycle(points, depths, fullRetract) - holes by the cycle of the post; false - it has none
//   file.arcTurns - the post takes several turns of a helix in one G2/G3 with the P word
//   file.startPath(x, y), file.endPath(), file.addLine(s), file.formatted([...]),
//   file.g0()..g3(), file.fmtX()..fmtF(), file.strFeed/strPlungeFeed/strSpindle,
//   file.comment(text), file.spindleOn(), file.spindleOff(), file.laserOn(dyn), file.laserOff()
//   file.options      - values of the options declared by the script: var options = [...]
//   file.ext          - plugin-specific extension object (Profile: bridges), may be undefined

// Append an array of gcode line strings to the file output.
function appendLines(file, lines) {
    for (var l = 0; l < lines.length; l++)
        file.addLine(lines[l]);
}

// Iterate over all tile positions and invoke callback(file, pathss, ox, oy)
// for each tile that has non-empty tool paths. Honours file.notTile.
// The callback gets roughing groups only; the finishing ones (file.finishFrom and
// on) are written right after it by finishCallback(file, pathss, from), which is
// finishingTile() unless the script passes its own.
function forEachTile(file, callback, finishCallback) {
    var props      = file.properties;
    var stepsX     = props.tiling.stepsX;
    var stepsY     = props.tiling.stepsY;
    var workWidth  = props.workRect.width;
    var workHeight = props.workRect.height;
    var spaceX     = props.tiling.spacingX;
    var spaceY     = props.tiling.spacingY;

    for (var xi = 0; xi < stepsX; xi++) {
        for (var yi = 0; yi < stepsY; yi++) {
            var ox     = (workWidth  + spaceX) * xi;
            var oy     = (workHeight + spaceY) * yi;
            var pathss = file.getToolPaths(ox, oy);
            var from   = Math.min(file.finishFrom, pathss.length);
            if (from > 0)
                callback(file, from < pathss.length ? pathss.slice(0, from) : pathss, ox, oy);
            if (from < pathss.length)
                (finishCallback || finishingTile)(file, pathss, from);
            if (file.notTile)
                return;
        }
    }
}

// Plunge to depth at the current XY (vertical feed).
function plungeTo(file, depth) {
    file.z = depth;
    file.addLine(file.formatted([file.g1(), file.fmtZ(depth), file.strPlungeFeed]));
}

// ---------------------------------------------------------------------------
// Shared tile strategies.

// The depth passes of group i. A strategy takes either one list for all the groups
// or a function that gives the list of a group -- for groups of different depths.
function depthsOf(depths, i) {
    return typeof depths === "function" ? depths(i) : depths;
}

// Laser: every curve is one pass, no depth. Power comes with the curve: idle ones
// (run-up, hole skip, row change of a fast raster) are written with S0.
// Curves that continue each other are not split by a rapid: the head must not
// stop between the run-up and the burn.
function laserTile(file, pathss) {
    file.addLine(file.laserOn(true));
    var end = null;
    for (var i = 0; i < pathss.length; i++) {
        var paths = pathss[i];
        for (var j = 0; j < paths.length; j++) {
            var path = paths[j];
            var start = path.points[0];
            if (!end || Math.abs(end.x - start.x) > 1e-6 || Math.abs(end.y - start.y) > 1e-6)
                file.startPath(start.x, start.y);
            appendLines(file, file.pathLines(path));
            file.endPath();
            end = path.closed ? start : path.points[path.points.length - 1];
        }
    }
}

// Finishing pass: one lap per level, always in the direction of the path. The lead
// into the wall is a part of the path, and its start is already milled out, so the
// tool goes down there straight and leaves the wall before it is lifted.
function finishingTile(file, pathss, from) {
    var depths = file.getFinishDepths();
    for (var i = from; i < pathss.length; i++) {
        for (var j = 0; j < pathss[i].length; j++) {
            var path  = pathss[i][j];
            var start = path.points[0];
            for (var d = 0; d < depths.length; d++) {
                file.startPath(start.x, start.y);
                plungeTo(file, depths[d]);
                appendLines(file, file.pathLines(path));
                file.endPath();
            }
        }
    }
}

// Milling profile: closed contour -> spiral ramp (or plunge per level),
// open contour -> zigzag alternating direction, several segments -> step-down.
function millingProfileTile(file, pathss, levels) {
    for (var i = 0; i < pathss.length; i++) {
        var paths = pathss[i];
        var depths = depthsOf(levels, i);
        if (paths.length === 1) {
            var path = paths[0];
            var back = path.closed ? null : path.reversed();
            file.startPath(path.points[0].x, path.points[0].y);
            if (path.closed) {
                if (file.spiralRamp) {
                    // Spiral: ramp down through each depth pass, then one flat finishing pass
                    for (var d = 0; d < depths.length; d++)
                        appendLines(file, file.pathLines(path, depths[d]));
                    appendLines(file, file.pathLines(path));
                } else {
                    // Plunge straight down at each step; no spiral step left to clean up
                    for (var d = 0; d < depths.length; d++) {
                        plungeTo(file, depths[d]);
                        appendLines(file, file.pathLines(path));
                    }
                }
            } else {
                if (file.spiralRamp) {
                    // Zigzag: alternate direction on each depth pass
                    for (var d = 0; d < depths.length; d++)
                        appendLines(file, file.pathLines(d & 1 ? back : path, depths[d]));
                    appendLines(file, file.pathLines(depths.length & 1 ? back : path));
                } else {
                    // Still alternate: plunging where the tool already stands is cheaper
                    for (var d = 0; d < depths.length; d++) {
                        plungeTo(file, depths[d]);
                        appendLines(file, file.pathLines(d & 1 ? back : path));
                    }
                }
            }
            file.endPath();
        } else {
            // Multiple segments: step-down across all segments at each depth level.
            // They may be far apart (thermal pads, hatch strokes), so every move
            // between them goes above the board: at Z0 the tool would drag over copper.
            for (var d = 0; d < depths.length; d++) {
                for (var j = 0; j < paths.length; j++) {
                    file.startPath(paths[j].points[0].x, paths[j].points[0].y);
                    plungeTo(file, depths[d]);
                    appendLines(file, file.pathLines(paths[j]));
                    file.endPath();
                }
            }
        }
    }
}

// Milling pocket (offset loops): consecutive loops of the SAME pocket (i
// unchanged) are linked at depth, but only when the move stays inside what these
// loops cut (file.linkIsFree): with a limited number of steps a strip of stock is
// left between them, and there may be an island. A jump longer than three tool
// diameters is a break anyway -- lift and re-enter. Crossing to a different pathss[i] always
// lifts, even when its start point lands close by: separate i's are
// independently computed regions (e.g. two nearby drilled pads) with no
// guarantee their boundaries actually touch -- dragging the tool through
// whatever solid stock sits between them at full depth breaks it.
// An open path (Voronoi bridges) is cut back and forth on alternate depth
// passes: returning to its start in a straight line would cut across the copper.
function millingPocketTile(file, pathss, levels) {
    var toolDiameter = file.tool.diameter;
    var prevPt = pathss[0][0].points[0];
    var prevI = 0;
    file.startPath(prevPt.x, prevPt.y);

    for (var i = 0; i < pathss.length; i++) {
        var paths = pathss[i];
        var depths = depthsOf(levels, i);
        for (var d = 0; d < depths.length; d++) {
            for (var j = 0; j < paths.length; j++) {
                var path = paths[j];
                var first = path.points[0];
                var last = path.points[path.points.length - 1];
                var back = !path.closed && (d & 1) !== 0;
                var pt = back ? last : first;
                var dx = pt.x - prevPt.x;
                var dy = pt.y - prevPt.y;
                if (i !== prevI || Math.sqrt(dx * dx + dy * dy) > toolDiameter * 3
                    || !file.linkIsFree(i, prevPt.x, prevPt.y, pt.x, pt.y)) {
                    file.endPath();
                    file.startPath(pt.x, pt.y);
                }
                prevPt = path.closed ? pt : (back ? first : last); // where the tool ends up
                prevI = i;
                file.addLine(file.formatted([file.g1(), file.fmtX(pt.x), file.fmtY(pt.y)]));
                plungeTo(file, depths[d]);
                appendLines(file, file.pathLines(back ? path.reversed() : path));
            }
        }
    }
    file.endPath();
}

// Milling raster: every stroke is its own pass at every depth.
function millingRasterTile(file, pathss, levels) {
    for (var i = 0; i < pathss.length; i++) {
        var paths = pathss[i];
        var depths = depthsOf(levels, i);
        for (var d = 0; d < depths.length; d++) {
            for (var j = 0; j < paths.length; j++) {
                file.startPath(paths[j].points[0].x, paths[j].points[0].y);
                plungeTo(file, depths[d]);
                appendLines(file, file.pathLines(paths[j]));
                file.endPath();
            }
        }
    }
}

// Profile-like plugin (Thermal, CrossHatch, ...): laser or milling profile.
function profileGenerate(file) {
    var depths = file.getDepths();
    forEachTile(file, function(file, pathss) {
        if (file.laser)
            laserTile(file, pathss);
        else
            millingProfileTile(file, pathss, depths);
    });
}
