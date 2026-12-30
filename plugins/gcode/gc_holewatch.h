/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "abstract_file.h"
#include "abstract_shape.h"
#include "ft_model.h"
#include "project.h"

#include <QTimer>
#include <QWidget>

namespace GCode {

// Следит, не сменились ли отверстия, пока форма на экране: в дереве показали
// другой вид модели, сняли отметку с тела, закрыли файл. Таблицу строят по
// открытии формы, и без этого она показывала бы прежнее.
class HoleWatch final : public QObject {
    struct Hole {
        int32_t file;
        QString name;
        QPointF pos;
        double diameter;
        bool operator==(const Hole&) const = default;
    };
    QWidget* form_;
    std::span<Criteria> criterias_;
    std::function<void()> changed_;
    std::vector<Hole> holes_;
    QTimer timer_;
    bool connected_{};

    std::vector<Hole> holes() const {
        std::vector<Hole> holes;
        for(AbstractFile* file: App::project().files())
            for(const GraphicObject& go: file->getDataForGC(criterias_, GCType::Drill)) {
                const double* diameter = std::any_cast<double>(&go.raw);
                holes.emplace_back(file->id(), go.name, go.pos, diameter ? *diameter : 0.0);
            }
        for(auto* shape: App::project().shapes(::Gi::Type::ShCircle))
            if(const auto hole = shape->hole(); hole && shape->isVisible()) holes.emplace_back(-1, shape->name(), hole->center, hole->diameter);
        return holes;
    }

public:
    HoleWatch(QWidget* form, std::span<Criteria> criterias, std::function<void()> changed)
        : QObject{form}
        , form_{form}
        , criterias_{criterias}
        , changed_{std::move(changed)} {
        // Щелчок по виду меняет сразу много строк -- отзываемся один раз.
        timer_.setSingleShot(true);
        timer_.setInterval(100);
        connect(&timer_, &QTimer::timeout, this, [this] {
            if(form_->isVisible() && holes() != holes_) changed_();
        });
    }

    // Форма построила таблицу: отсчёт изменений -- отсюда.
    void sync() {
        holes_ = holes();
        if(connected_ || !App::fileModelPtr()) return; // формы создают раньше дерева
        connected_ = true;
        auto start = [this] { timer_.start(); };
        connect(App::fileModelPtr(), &QAbstractItemModel::dataChanged, this, start);
        connect(App::fileModelPtr(), &QAbstractItemModel::rowsInserted, this, start);
        connect(App::fileModelPtr(), &QAbstractItemModel::rowsRemoved, this, start);
    }
};

} // namespace GCode
