// Your own output in its simplest form: approach, plunge, path, retract --
// again on every depth pass.

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    var depths = file.getDepths();
    forEachTile(file, function (file, groups) {
        groups.forEach(function (paths) {
            paths.forEach(function (path, number) {
                file.addLine(file.comment("path " + (number + 1) + ", " + path.length.toFixed(1) + " mm"));
                depths.forEach(function (z) {
                    file.startPath(path.points[0].x, path.points[0].y);
                    plungeTo(file, z);
                    appendLines(file, file.pathLines(path));
                    file.endPath();
                });
            });
        });
    });
}
