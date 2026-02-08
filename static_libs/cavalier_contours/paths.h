#pragma once

#include "path.h"

#include <QDebug>

namespace CC {

struct Paths {
    cavc_plinelist* plinelist{};

    Paths();
    Paths(std::initializer_list<Path> paths);

    struct Iter {
        const Paths* path{};
        const Paths* sent{};
        Iter& operator--() {
            return --sent, *this;
        }
        Iter& operator++() {
            return ++sent, *this;
        }
        bool operator!=(const Iter& it) const { return sent != it.sent; }
        Path operator*() const { return path->at(sent - path); }
    };
    using const_iterator = Iter;

    Iter begin() const;
    Iter end() const;

    uint32_t size() const;
    bool empty() const;

    Path pop();
    Path front() const;
    Path back() const;

    Path emplace_back(Path path);
    void push_back(const Path& path);
    void push_back(Path&& path);

    Path remove(uint32_t index);

    Path operator[](uint32_t index) const;
    Path at(uint32_t index) const;

    operator QPainterPath() const;
};

inline QDebug operator<<(QDebug debug, const Paths& vec) {
    return QtPrivate::printSequentialContainer(std::move(debug), "cPaths", vec);
}

} // namespace CC
