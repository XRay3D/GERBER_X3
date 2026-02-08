#include "paths.h"

namespace CC {

Paths::Paths() { cavc_plinelist_create(0, &plinelist); }

Paths::Paths(std::initializer_list<Path> paths) {
    cavc_plinelist_create(paths.size(), &plinelist);
    for(auto&& path: paths) push_back(path);
}

Paths::Iter Paths::begin() const { return {this, this}; }

Paths::Iter Paths::end() const { return {this, this + size()}; }

uint32_t Paths::size() const {
    uint32_t count{};
    cavc_plinelist_get_count(plinelist, &count);
    return count;
}

bool Paths::empty() const { return !size(); }

Path Paths::pop() {
    cavc_pline* pline{};
    cavc_plinelist_pop(plinelist, const_cast<const cavc_pline**>(&pline));
    return Path{pline};
}

Path Paths::front() const { return at(0); }

Path Paths::back() const { return at(size() - 1); }

Path Paths::emplace_back(Path path) {
    cavc_plinelist_push(plinelist, path.pline);
    return path;
}

void Paths::push_back(const Path& path) {
    cavc_pline* pline{};
    cavc_pline_clone(path.pline, const_cast<const cavc_pline**>(&pline));
    cavc_plinelist_push(plinelist, pline);
}

void Paths::push_back(Path&& path) {
    cavc_plinelist_push(plinelist, path.pline);
    path.own = false;
}

Path Paths::remove(uint32_t index) {
    Path path{};
    cavc_plinelist_take(plinelist, index, const_cast<const cavc_pline**>(&path.pline));
    path.own = true;
    return path;
}

Path Paths::operator[](uint32_t index) const { return at(index); }

Path Paths::at(uint32_t index) const {
    cavc_pline* pline{};
    cavc_plinelist_get_pline(plinelist, index, const_cast<const cavc_pline**>(&pline));
    return Path{pline};
}

Paths::operator QPainterPath() const {
    if(empty()) return {};
    QPainterPath pp{front()};
    for(uint32_t i{1}; i < size(); ++i) pp.addPath(at(i));
    return pp;
}

} // namespace CC
