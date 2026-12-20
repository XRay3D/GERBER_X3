/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "doublespinbox.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTimer>
#include <QtQml/QJSEngine>
#include <cmath>

namespace {

// Один движок на всё приложение: спинбоксы живут только в GUI-потоке, а
// движок на каждый -- это десятки мегабайт на форму. Родитель -- qApp:
// уходит вместе с приложением, а не в деструкторе статиков.
QJSEngine& jsEngine() {
    static QJSEngine* engine = new QJSEngine{qApp};
    return *engine;
}

// Выражение пользователя -> JS. Имена Math (pi, Sqrt, ...) -- в любом
// регистре, но в JS уходят в каноническом написании: Math.pi там undefined.
// \b не даёт тронуть экспоненту в 1e3, (?<!\.) -- уже написанное Math.PI.
QString fixMath(QString str) {
    static const QStringList names{
        u"E"_s, u"LN10"_s, u"LN2"_s, u"LOG10E"_s, u"LOG2E"_s, u"PI"_s, u"SQRT1_2"_s, u"SQRT2"_s,
        u"abs"_s, u"acos"_s, u"acosh"_s, u"asin"_s, u"asinh"_s, u"atan"_s, u"atan2"_s, u"atanh"_s,
        u"cbrt"_s, u"ceil"_s, u"clz32"_s, u"cos"_s, u"cosh"_s, u"exp"_s, u"expm1"_s, u"floor"_s,
        u"fround"_s, u"hypot"_s, u"imul"_s, u"log"_s, u"log10"_s, u"log1p"_s, u"log2"_s, u"max"_s,
        u"min"_s, u"pow"_s, u"random"_s, u"round"_s, u"sign"_s, u"sin"_s, u"sinh"_s, u"sqrt"_s,
        u"tan"_s, u"tanh"_s, u"trunc"_s};
    static const QRegularExpression re{
        u"(?<![.\\w])("_s + names.join(u'|') + u")\\b"_s,
        QRegularExpression::CaseInsensitiveOption};

    QString out;
    qsizetype last{};
    for(auto it = re.globalMatch(str); it.hasNext();) {
        const auto m = it.next();
        out += QStringView{str}.mid(last, m.capturedStart() - last);
        const QString word = m.captured(1);
        auto canon = std::ranges::find_if(names, [&](const QString& n) { return n.compare(word, Qt::CaseInsensitive) == 0; });
        out += u"Math."_s + *canon;
        last = m.capturedEnd();
    }
    out += QStringView{str}.mid(last);
    out.replace(u',', u'.');
    return out;
}

// В движок пускаем только арифметику: числа, операторы, скобки и Math.*.
// Иначе ввод в поле -- это исполнение произвольного JS (while(1) повесит GUI).
bool isArithmetic(const QString& js) {
    static const QRegularExpression mathName{uR"(Math\.[A-Za-z0-9_]+)"_s};
    static const QRegularExpression allowed{uR"(^[0-9eE.\s+\-*/%()]*$)"_s};
    QString rest = js;
    rest.remove(mathName);
    return allowed.match(rest).hasMatch();
}

} // namespace

DoubleSpinBox::DoubleSpinBox(QWidget* parent)
    : QDoubleSpinBox{parent} {
    lineEdit()->installEventFilter(this);
    lineEdit()->setValidator(nullptr);
    installEventFilter(this);
    setToolTipDuration(0);
}

void DoubleSpinBox::setRange(double min, double max) {
    QDoubleSpinBox::setRange(min, max), updateToolTip();
}

void DoubleSpinBox::setMaximum(double max) {
    QDoubleSpinBox::setMaximum(max), updateToolTip();
}

void DoubleSpinBox::setMinimum(double min) {
    QDoubleSpinBox::setMinimum(min), updateToolTip();
}

void DoubleSpinBox::flicker() {
    if(qFuzzyIsNull(value()))
        for(int i{}; i < 6;) {
            QTimer::singleShot(++i * 150, Qt::CoarseTimer, this, &DoubleSpinBox::red);
            QTimer::singleShot(++i * 150, Qt::CoarseTimer, this, &DoubleSpinBox::normal);
        }
}

bool DoubleSpinBox::eventFilter(QObject* watched, QEvent* event) {
    if(lineEdit() == watched && event->type() == QEvent::MouseButtonRelease) {
        lineEdit()->setSelection(0, lineEdit()->text().length() - suffix().length());
    } else if(this == watched && (event->type() == QEvent::KeyRelease || event->type() == QEvent::KeyPress)) {
        auto key = static_cast<QKeyEvent*>(event)->key();
        // Delete в конце числа съел бы суффикс. Выделенному это не грозит:
        // щелчок выделяет число без суффикса и оставляет курсор в его конце.
        if(key == Qt::Key_Delete && !lineEdit()->hasSelectedText()
            && lineEdit()->cursorPosition() == (lineEdit()->text().length() - suffix().length()))
            return true;
    }
    return QDoubleSpinBox::eventFilter(watched, event);
}

void DoubleSpinBox::red() { setStyleSheet(u"QWidget{ background-color: red; }"_s); }

void DoubleSpinBox::normal() { setStyleSheet({}); }

void DoubleSpinBox::updateToolTip() {
    setToolTip(QString(QObject::tr("Range from %1 to %2.")).arg(minimum()).arg(maximum()));
}

// Shift или Ctrl -- точный шаг, пока модификатор зажат. Свой шаг формы
// (depthform ставит 0.005) запоминаем и возвращаем, а не затираем единицей.
void DoubleSpinBox::keyPressEvent(QKeyEvent* event) {
    static const auto decimalPoint = QLocale().decimalPoint();
    if(event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier) && !savedStep_) {
        savedStep_ = singleStep();
        setSingleStep(std::min(0.01, *savedStep_));
    }
    if(event->text() == u'.' || event->text() == u',') {
        QKeyEvent ke{event->type(), decimalPoint == u'.' ? Qt::Key_Period : Qt::Key_Comma, event->modifiers(), decimalPoint};
        QDoubleSpinBox::keyPressEvent(&ke);
        event->accept();
    } else
        QDoubleSpinBox::keyPressEvent(event);
}

void DoubleSpinBox::keyReleaseEvent(QKeyEvent* event) {
    // Отпускание самого модификатора приходит ещё с ним в modifiers().
    const bool modifierReleased = event->key() == Qt::Key_Shift || event->key() == Qt::Key_Control
        || !(event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
    if(modifierReleased) restoreStep();
    QDoubleSpinBox::keyReleaseEvent(event);
}

// Отпускание модификатора достанется уже другому полю (Shift+Tab, Ctrl+...).
void DoubleSpinBox::focusOutEvent(QFocusEvent* event) {
    restoreStep();
    QDoubleSpinBox::focusOutEvent(event);
}

void DoubleSpinBox::restoreStep() {
    if(!savedStep_) return;
    setSingleStep(*savedStep_);
    savedStep_.reset();
}

double DoubleSpinBox::valueFromText(const QString& /*text*/) const {
    return value_.value_or(value());
}

QValidator::State DoubleSpinBox::validate(QString& input, int& pos) const {
    // Invalid      0 Строка явно недействительна.
    // Intermediate 1 Строка является вероятным промежуточным значением.
    // Acceptable   2 Строка приемлема в качестве конечного результата; то есть это действительно.
    if(input.size() == 0) return QValidator::Intermediate;
    if(input.count(u'(') != input.count(u')')) return QValidator::Intermediate;
    if(pos) { // два оператора подряд
        static const QRegularExpression re{uR"([.,/*\-+]{2,})"_s};
        if(re.match(input).hasMatch()) return QValidator::Invalid;
    }

    QString expr = input;
    if(const QString sfx = suffix(); !sfx.isEmpty() && expr.endsWith(sfx)) expr.chop(sfx.size());
    expr = fixMath(expr);
    if(!isArithmetic(expr)) {
        value_ = std::nullopt;
        return QValidator::Intermediate;
    }

    const QJSValue val = jsEngine().evaluate(expr);
    // NaN (0/0, sqrt(-1)) и бесконечность -- не число: дальше они ушли бы в
    // геометрию (GMP на NaN падает).
    if(val.isError() || !val.isNumber() || !std::isfinite(val.toNumber())) {
        value_ = std::nullopt;
        return QValidator::Intermediate;
    }
    value_ = val.toNumber();
    return QValidator::Acceptable;
}
