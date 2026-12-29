// Scripted toolpath: the paths were built by scripts/toolpaths/<name>.js, which
// also named the output strategy. The text is written by the shared strategies.
function generate(file) {
    var strategy = file.param("Strategy");
    var depths = file.getDepths();

    // The script gave the groups depths of their own: tp.cut(lines, depth).
    var own = file.param("Depths");
    if (own) {
        if (typeof depthsOf !== "function")
            throw new Error("common_gcode.js is older than toolpath.js: delete it, the program will unpack a new one");
        var list = String(own).split(" ").map(Number);
        var cache = {};
        depths = function(i) {
            if (!(i < list.length))
                throw new Error("group " + i + " has no depth: the groups were changed after the script");
            return cache[i] || (cache[i] = file.getDepthsTo(list[i]));
        };
    }

    forEachTile(file, function(file, pathss) {
        if (file.laser)
            laserTile(file, pathss);
        else if (strategy === "pocket")
            millingPocketTile(file, pathss, depths);
        else if (strategy === "raster")
            millingRasterTile(file, pathss, depths);
        else
            millingProfileTile(file, pathss, depths);
    });
}
