/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
// module;

#include "my_cavalier_contours.h"

namespace CC {

Offset::Offset() {
    cavc_pline_parallel_offset_o_create(&options);
    cavc_pline_parallel_offset_o_init(options);
    cavc_shape_offset_o_init(&shape_options);
}

Offset::~Offset() {
    cavc_pline_parallel_offset_o_f(options);
}

Paths Offset::offset(Path path, double offset) {
    offset *= 0.5; // NOTE debug
    Paths paths;

    if(path.size() && !path.is_closed()) {
        path.reserve(path.size() * 2);
        CC::Path tmp = path;
        tmp.invert_direction();
        path.back().setBulge(tmp.front().bulge);
        for(auto i{1u}; i < (tmp.size() - 1u); ++i) path.emplace_back(tmp[i]);
        path.set_closed();
    }

    qInfo() << "pos_equal_eps" << options->pos_equal_eps;
    qInfo() << "slice_join_eps" << options->slice_join_eps;
    qInfo() << "offset_dist_eps" << options->offset_dist_eps;
    qInfo() << "handle_self_intersects" << options->handle_self_intersects;

    options->slice_join_eps *= 0.1;
    options->offset_dist_eps *= 0.1;

    assert(cavc_pline_parallel_offset(path.pline, offset, options, const_cast<const cavc_plinelist**>(&paths.plinelist)) == 0);
    return paths;
}

} // namespace CC
