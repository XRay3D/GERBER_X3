// Drilling gcode generation (peck drilling).
// Requires: common_gcode.js

function generate(file) {
    var depths         = file.getDepths();
    // Plugin setting: lift the drill out of the hole between passes (chip
    // removal), or just hop up a little inside it (chip breaking).
    var fullRetract = file.fullRetract;
    var plunge      = file.properties.plunge;
    // Rapids must stop short of the bottom that is ALREADY drilled.
    var gap = file.toolOneTurnCut > 0 ? file.toolOneTurnCut * 4 : 0.5;

    forEachTile(file, function(file, pathss) {
        var path = pathss[0][0]; // drill points are in the first Geo::Polyline of the first Geo::Polygons
        for (var k = 0; k < path.length; k++) {
            var pt = path[k];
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
