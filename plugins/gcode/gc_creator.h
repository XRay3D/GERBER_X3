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
#pragma once

#include "gc_types.h"
#include "gi_error.h"
#include "myclipper.h"

#include <QObject>

#include <cancelation.h>
#include <condition_variable>
#include <mutex>

namespace ranges = r;
namespace rviews = r::views;

// namespace Gi {
// class Error;
// }

void dbgCurves(Curves cs, const QString& fileName, QColor color = Qt::red, bool closed = false, const Tool& tool = {0.});

inline void dbgCurves(Curvess pss, const QString& fileName, QColor color = Qt::red, bool closed = false, const Tool& tool = {0.}) {
    if(pss.empty())
        return;
    for(auto&& curves: pss | v::drop(1))
        pss.front().m_curves.insert(
            pss.front().m_curves.end(),
            curves.m_curves.begin(),
            curves.m_curves.end());
    dbgCurves(pss.front(), fileName, color, closed, tool);
}

namespace GCode {

class File;

class Creator : public QObject, public ProgressCancel {
    Q_OBJECT

public:
    Creator();
    void reset();
    //    Creator(const Curves& workingCurves, const bool convent, SideOfMilling side);
    ~Creator() override;

    File* file() const;

    std::pair<int, int> getProgress();
#if 0 // FIXME
    Curvess& groupedCurves(Grouping group, /*Point::Type*/ int32_t offset = uScale, bool skipFrame = {});
    void grouping(Grouping group, PolyTree& node);
#endif
    Curve boundOfCurves(const Curves& curves, /*Point::Type*/ int32_t k) const;

    void createGc(Params* gcp);

    void continueCalc(bool fl = true);

    //    static void //PROG .3setProgMax(int progressMax);
    //    static void //PROG //PROG .3setProgMaxAndVal(int progressMax, int progressVal);
    //    static void //PROG setProgInc();

    QString msg;

    std::vector<Gi::Error*> items;

    bool checkMillingFl{};

private:
    void addRawCurves(Curves&& curves);

    Params getGcp() const;
    void setGcp(const Params& gcp_);

signals:
    void fileReady(File* file);
    void canceled();
    void errorOccurred(int = 0);

protected:
    bool checkMilling(SideOfMilling side);

    void stacking(Curves& curves);

    /////////////////////////////////////////////////
    /// \brief склеивает пути при совпадении конечных точек
    /// \param curves - пути
    /// \param maxDist - максимальное расстояние между конечными точками
    // void mergeCurves(Curves& curves, const double maxDist = 0.0);
#if 0 // FIXME
    void markPolyTreeDByNesting(PolyTree& polynode);
    void sortPolyTreeByNesting(PolyTree& polynode);
#endif
    std::unordered_map<void*, int> nesting;

    virtual void create() { }             /* = 0; */
    virtual uint32_t type() { return 0; } /* = 0; */
    virtual bool possibleTest() const { return false; }

    //    inline static ClipperBase* clipperPtr_;
    //    inline static bool cancel_;
    //    static inline int //PROG  progressMax_;
    //    static inline int //PROG progressVal_;

    File* file_ = nullptr;
    Curves closedSrcCurves;
    Curves openSrcCurves;
    Curves returnPs;
    Curvess returnPss;
    Curvess supportPss;
    Curvess groupedPss;

    double toolDiameter{};
    double dOffset{};
    /*Point::Type*/ int32_t stepOver{};
    Params gcp_;

    void isContinueCalc();

private:
    std::mutex mutex;
    std::condition_variable cv;
};

} // namespace GCode

#include "app.h"
