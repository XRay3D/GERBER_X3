/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                          *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "commandline.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QMessageBox>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QTimer>
#include <cmath>
#include <cstdio>

using namespace Qt::Literals;

namespace Cli {

namespace {

QStringList errors_;
bool active_{};

// Окна сообщений в сценарии нажать некому: exec() ждал бы вечно. Текст -- в
// ошибки, а окно закрывается отказом: ни «Да», ни «Продолжить» сценарий сам
// не выбирает.
class BoxCloser final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Show)
            if(auto* box = qobject_cast<QMessageBox*>(watched)) {
                QString text = box->text();
                if(Qt::mightBeRichText(text)) text = QTextDocumentFragment::fromHtml(text).toPlainText();
                fail(text);
                QTimer::singleShot(0, box, &QDialog::reject);
            }
        return false;
    }
};
BoxCloser* closer{};

} // namespace

Error::Error(const QString& message)
    : std::runtime_error{message.toStdString()} { }
Error::~Error() = default;
UsageError::~UsageError() = default;

bool Values::has(const QString& name) const {
    return r::contains(items, name, &std::pair<QString, QString>::first);
}

QString Values::value(const QString& name, const QString& byDefault) const {
    const auto it = r::find(items, name, &std::pair<QString, QString>::first);
    return it == items.end() ? byDefault : it->second;
}

QStringList Values::all(const QString& name) const {
    QStringList list;
    for(const auto& [key, value]: items)
        if(key == name) list << value;
    return list;
}

bool active() { return active_; }

void start() {
    active_ = true;
    // Системное окно сообщения -- не QWidget: ни закрыть его, ни прочесть.
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    qApp->installEventFilter(closer = new BoxCloser{qApp});
}

void stop() {
    active_ = false;
    delete closer;
    closer = nullptr;
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
}

void fail(const QString& message) { errors_ << message.simplified(); }

void check() {
    if(const QStringList errors = std::exchange(errors_, {}); !errors.isEmpty())
        throw Error{errors.join(u"; "_s)};
}

void wait(const std::function<bool()>& ready) {
    while(!ready()) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
}

void print(const QString& text) {
    const QByteArray line = text.toLocal8Bit() + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}

double toNumber(const QString& name, const QString& value) {
    bool ok{};
    const double number = value.toDouble(&ok);
    if(!ok || !std::isfinite(number)) throw UsageError{u"%1: \"%2\" is not a number"_s.arg(name, value)};
    return number;
}

int toInt(const QString& name, const QString& value) {
    bool ok{};
    const int number = value.toInt(&ok);
    if(!ok) throw UsageError{u"%1: \"%2\" is not a whole number"_s.arg(name, value)};
    return number;
}

bool toBool(const QString& name, const QString& value) {
    const QString word = value.toLower();
    if(word == u"yes" || word == u"on" || word == u"true" || word == u"1") return true;
    if(word == u"no" || word == u"off" || word == u"false" || word == u"0") return false;
    throw UsageError{u"%1: \"%2\", yes or no expected"_s.arg(name, value)};
}

std::pair<double, double> toPair(const QString& name, const QString& value, QChar separator) {
    const QStringList parts = value.split(separator);
    if(parts.size() != 2) throw UsageError{u"%1: \"%2\", two numbers expected, like 10%3%4"_s.arg(name, value, separator, u"5"_s)};
    return {toNumber(name, parts[0]), toNumber(name, parts[1])};
}

int toChoice(const QString& name, const QString& value, const QStringList& choices) {
    if(const auto index = choices.indexOf(value, 0, Qt::CaseInsensitive); index >= 0) return int(index);
    throw UsageError{u"%1: \"%2\", expected one of: %3"_s.arg(name, value, choices.join(u", "_s))};
}

bool fits(const QString& mask, const QString& name) {
    const QString pattern = QRegularExpression::wildcardToRegularExpression(mask, QRegularExpression::NonPathWildcardConversion);
    return mask == name || QRegularExpression{pattern}.match(name).hasMatch();
}

QString number(double value) {
    QString text = QString::number(value, 'f', 6);
    while(text.endsWith(u'0')) text.chop(1);
    if(text.endsWith(u'.')) text.chop(1);
    return text == u"-0" ? u"0"_s : text;
}

} // namespace Cli
