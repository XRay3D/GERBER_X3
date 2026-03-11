
#include "pathgroupnode.h"

CurveGroupNode::CurveGroupNode()
    : FileTree::Node{FileTree::CurveGroup} {
}

bool CurveGroupNode::setData(const QModelIndex& /*index*/, const QVariant& /*value*/, int /*role*/) {
    return {};
}

Qt::ItemFlags CurveGroupNode::flags(const QModelIndex& /*index*/) const {
    return {};
}

QVariant CurveGroupNode::data(const QModelIndex& /*index*/, int /*role*/) const {
    return {};
}

void CurveGroupNode::menu(QMenu& /*menu*/, FileTree::View* /*tv*/) {
}
