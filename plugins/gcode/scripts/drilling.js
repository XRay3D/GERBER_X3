// Drilling gcode generation (peck drilling, slot milling, holes milled as a profile or a pocket).
// Requires: common_gcode.js

// Slots: one path each -- the slot axis, or a closed contour when the slot is
// wider than the tool. An axis is cut back and forth, going deeper at each end.
function slotTile(file, paths, depths) {
    for (var j = 0; j < paths.length; j++) {
        var path = paths[j];
        file.startPath(path.points[0].x, path.points[0].y);
        var back = path.closed ? path : path.reversed();
        for (var d = 0; d < depths.length; d++) {
            plungeTo(file, depths[d]);
            appendLines(file, file.pathLines(d & 1 ? back : path));
        }
        file.endPath();
    }
}

function generate(file) {
    var depths         = file.getDepths();
    // Holes too large for a drill are milled: 1 -- along the edge, 2 -- as a pocket.
    var holeMilling = file.param("HoleMilling");
    if (holeMilling) {
        forEachTile(file, function(file, pathss) {
            if (file.laser)
                laserTile(file, pathss);
            else if (holeMilling === 2)
                millingPocketTile(file, pathss, depths);
            else
                millingProfileTile(file, pathss, depths);
        });
        return;
    }
    // Plugin setting: lift the drill out of the hole between passes (chip
    // removal), or just hop up a little inside it (chip breaking).
    var fullRetract = file.fullRetract;
    var plunge      = file.properties.plunge;
    // Rapids must stop short of the bottom that is ALREADY drilled.
    var gap = file.tool.feedPerTurn > 0 ? file.tool.feedPerTurn * 4 : 0.5;

    forEachTile(file, function(file, pathss) {
        if (file.slotMilling) {
            if (file.laser)
                laserTile(file, pathss);
            else
                slotTile(file, pathss[0], depths);
            return;
        }
        var points = pathss[0][0].points; // drill points are in the first Geo::Polyline of the first Geo::Polygons
        if (file.drillCycle(points, depths, fullRetract)) // canned cycles, if the post has them
            return;
        for (var k = 0; k < points.length; k++) {
            var pt = points[k];
            file.startPath(pt.x, pt.y);
            for (var d = 0; d < depths.length; d++) {
                file.addLine(file.formatted([file.g1(), file.fmtZ(depths[d]), file.strPlungeFeed]));
                if (d < depths.length - 1) {
                    if (fullRetract)
                        file.addLine(file.formatted([file.g0(), file.fmtZ(plunge)]));
                    file.addLine(file.formatted([file.g0(), file.fmtZ(Math.min(depths[d] + gap, plunge))]));
                }
            }
            file.endPath();
        }
    });
}
