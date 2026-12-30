// Profile gcode generation (milling spiral/zigzag + laser + bridges/tabs).
// Requires: common_gcode.js

// Shown in the settings of the operation; the values come as file.options.
var options = [
    // The order is applied when the toolpath is calculated, before this script.
    { name: "order", type: "choice", default: "levels",
      values: [
          { value: "levels", label: { en: "by nesting level over the board", ru: "по уровням вложенности на всей плате" } },
          { value: "parts", label: { en: "part by part", ru: "по деталям" } },
      ],
      label: { en: "Milling sequence", ru: "Порядок фрезерования" },
      tip: { en: "Acts on the toolpaths created after the change.", ru: "Действует на траектории, созданные после изменения." } },
];

function generate(file) {
    var depths  = file.getDepths();
    var bridges = file.ext && file.ext.hasBridges;
    forEachTile(file, function(file, pathss) {
        if (file.laser)
            laserTile(file, pathss);
        else if (bridges)
            bridgesTile(file, pathss, depths);
        else
            millingProfileTile(file, pathss, depths);
    }, bridges ? function(file, pathss, from) {
        bridgesTile(file, pathss, file.getFinishDepths(), from);
    } : undefined);
}

// Full-height tabs are crossed at clearance. For lower tabs, on
// passes below the tab top the cutter climbs over each bridge to the tab top
// and comes right back down -- XY feed never stops, no vertical plunges.
// Geometry (pieces, humps, cut discs) comes from C++ via file.ext (Profile::BridgesApi):
//   ext.chain(path)  -> [{path, bridge}]   the path cut by the bridges, in the order of travel
//   ext.split(path)  -> {up, flat, down}   (flat is null when the hump is a triangle)
// from is set for the finishing pass (see finishingTile): paths from that one on are
// walked one way, lifting between the levels; the start is already milled out.
function bridgesTile(file, pathss, depths, from) {
    var finish = from !== undefined;
    var ext    = file.ext;
    var tabTop = ext.tabTop;
    var spiral = file.spiralRamp && !finish;
    var full = tabTop >= 0;
    var clearance = file.properties.clearance;

    for (var i = finish ? from : 0; i < pathss.length; i++) {
        var paths = pathss[i];
        for (var j = 0; j < paths.length; j++) {
            var path  = paths[j];
            var chain = ext.chain(path);
            if (chain.length === 0) continue;

            // Path entirely under a bridge (contour smaller than the cut disc):
            // never go below the tab top, otherwise it's an ordinary piece.
            var passes = depths;
            if (chain.length === 1 && chain[0].bridge) {
                if (full) continue;
                chain[0].bridge = false;
                passes = [];
                for (var d = 0; d < depths.length; d++) {
                    var z = Math.max(depths[d], tabTop);
                    if (passes.length === 0 || passes[passes.length - 1] !== z)
                        passes.push(z);
                }
            }

            // Open path is walked back and forth (zigzag): plunging where the
            // tool already stands is cheaper.
            var open   = !path.closed;
            var zigzag = open && !finish;
            // Skip a full tab at the open end instead of touching Z0 on it.
            if (full && open && chain[0].bridge)
                chain.shift();
            var reversedChain = null;
            if (zigzag) {
                reversedChain = [];
                for (var k = chain.length - 1; k >= 0; k--)
                    reversedChain.push({ path: chain[k].path.reversed(), bridge: chain[k].bridge });
            }

            // One pass: ordinary pieces at depth, bridge pieces as a hump up to
            // the tab top. Down to the level along the first piece (ramp) or by
            // a vertical plunge.
            var millPass = function(chain, depth, ramp) {
                var first = true;
                for (var k = 0; k < chain.length; k++) {
                    var piece = chain[k];
                    if (full && piece.bridge) {
                        // Cross the entire compensated span above the surface.
                        file.endPath();
                        file.z = clearance;
                        appendLines(file, file.pathLines(piece.path));
                    } else if (full && k > 0 && chain[k - 1].bridge) {
                        plungeTo(file, depth);
                        appendLines(file, file.pathLines(piece.path));
                    } else if (piece.bridge && depth < tabTop) {
                        var hump = ext.split(piece.path);
                        // On an open end the tab runs to the very end of the
                        // path: no ramp on that side, stay at the tab top.
                        if (open && k === 0) {
                            plungeTo(file, tabTop);
                            appendLines(file, file.pathLines(hump.up));
                        } else {
                            appendLines(file, file.pathLines(hump.up, tabTop));
                        }
                        if (hump.flat)
                            appendLines(file, file.pathLines(hump.flat));
                        if (open && k === chain.length - 1)
                            appendLines(file, file.pathLines(hump.down));
                        else
                            appendLines(file, file.pathLines(hump.down, depth));
                    } else if (first && ramp) {
                        // A closed pass can end at clearance just after a tab.
                        if (full && file.z > 0 && d > 0)
                            plungeTo(file, passes[d - 1]);
                        appendLines(file, file.pathLines(piece.path, depth));
                    } else {
                        if (first && !ramp)
                            plungeTo(file, depth);
                        appendLines(file, file.pathLines(piece.path));
                    }
                    first = false;
                }
            };

            var start = chain[0].path.points[0];
            file.startPath(start.x, start.y);
            var pass = 0;
            for (var d = 0; d < passes.length; d++, pass++) {
                if (finish && d > 0) {
                    if (!full || file.z !== clearance) file.endPath();
                    file.startPath(start.x, start.y);
                }
                millPass(zigzag && (pass & 1) ? reversedChain : chain, passes[d], spiral);
            }
            if (spiral) // clean up the ramp step, as in millingProfileTile
                millPass(zigzag && (pass & 1) ? reversedChain : chain, passes[passes.length - 1], false);
            if (!full || file.z !== clearance) file.endPath();
        }
    }
}
