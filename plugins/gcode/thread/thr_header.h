#pragma once

#include <QHeaderView>
#include "thr_form.h"

namespace Threading {

class Header : public QHeaderView {
    Q_OBJECT

public:
    Header(Qt::Orientation orientation, QWidget* parent = nullptr);
    ~Header() override;
    Qt::CheckState checkBoxState{Qt::Unchecked};

    enum {
        XOffset = 5,
        DelegateSize = 16
    };

    void setAll(bool ch);
    void togle(int index);
    void set(int index, bool ch);
    static QRect getRect(const QRect& rect);
    // Место под галочку и подпись строки; подпись выделенной -- полужирная.
    static QSize sectionSize(const QString& text);

signals:
    void onChecked(int = -1);

protected:
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintSection(QPainter* painter, const QRect& rect, int logicalIndex) const override;

private:
    int lastMoveIndex_{-1}; // строка под мышью при протяжке правой кнопкой
    mutable std::vector<QRect> checkRect_;
    void setChecked(int index, bool ch);
    bool checked(int index) const;
    Model* model() const;
};

} // namespace Threading
