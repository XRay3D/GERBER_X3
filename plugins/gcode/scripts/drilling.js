// Drilling gcode generation (peck drilling).
// Requires: common_gcode.js

function generate(file) {
    var depths         = file.getDepths();
    var lift = file.toolOneTurnCut * 4;

    forEachTile(file, function(file, pathss) {
        var path = pathss[0][0]; // drill points are in the first Geo::Polyline of the first Geo::Polygons
        for (var k = 0; k < path.length; k++) {
            var pt = path[k];
            file.startPath(pt.x, pt.y);
            for (var d = 0; d < depths.length; d++) {
                file.addLine(file.formatted([file.g1(), file.fmtZ(depths[d]), file.strPlungeFeed]));
                if (d < depths.length - 1) {
                    // Retract from the completed peck, at most to the surface.
                    var retractZ = lift > 0 ? Math.min(0, depths[d] + lift) : 0;
                    file.addLine(file.formatted([file.g0(), file.fmtZ(retractZ)]));
                }
            }
            file.endPath();
        }
    });
}
