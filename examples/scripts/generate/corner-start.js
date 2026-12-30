// Changes a path before it is written: every closed contour starts in its lower
// left corner, so that the mark of the plunge is always in the same place.

function fromCorner(path) {
    if (!path.closed) return path;
    var points = path.points, best = 0;
    for (var i = 1; i < points.length; ++i)
        if (points[i].x + points[i].y < points[best].x + points[best].y) best = i;
    // The bulge belongs to the segment that starts at the point and moves with it.
    path.points = points.slice(best).concat(points.slice(0, best));
    return path;
}

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    forEachTile(file, function (file, groups) {
        millingProfileTile(file, groups.map(function (paths) { return paths.map(fromCorner); }), file.getDepths());
    });
}
