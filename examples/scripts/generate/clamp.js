// Goes around the clamps: what would run into them is cut out of the paths, and
// the tool is lifted there. The clamps are given in the coordinates of the scene.

var clamps = [
    geo.circle(0, 10, 6),                 // x, y, diameter
    geo.rectangle(30, 10, 8, 5),          // x, y of the centre, width, height
];

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    // The centre of the tool stays away by its radius and 0.5 mm more.
    var keepOut = geo.unite(clamps).offset(file.tool.diameter + 1);
    forEachTile(file, function (file, groups) {
        var free = [];
        groups.forEach(function (paths) {
            geo.lines(paths).subtract(keepOut).forEach(function (path) { free.push([path]); });
        });
        millingProfileTile(file, free, file.getDepths());
    });
}
