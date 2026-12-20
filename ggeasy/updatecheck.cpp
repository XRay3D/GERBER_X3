/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2026                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "updatecheck.h"

#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>
#include <algorithm>
#include <ranges>
#include <vector>

using namespace Qt::Literals;
namespace r = std::ranges;
namespace v = std::views;

namespace {

constexpr auto Repository = "https://github.com/XRay3D/GERBER_X3"_L1;
constexpr auto Group = "Updates"_L1;

// "v1.2.3-rc" -> {1, 2, 3}: ведущие цифры каждой части через точку.
std::vector<int> parts(QString ver) {
    ver = ver.trimmed();
    if(ver.startsWith(u'v') || ver.startsWith(u'V')) ver.remove(0, 1);
    static const QRegularExpression lead{u"^\\d+"_s};
    auto match = [](const QString& part) { return lead.match(part); };
    return ver.split(u'.')
        | v::transform(match)
        | v::take_while(&QRegularExpressionMatch::hasMatch)
        | v::transform([](const QRegularExpressionMatch& m) { return m.captured().toInt(); })
        | r::to<std::vector>();
}

} // namespace

bool isNewerVersion(const QString& tag, const QString& current) {
    auto a = parts(tag), b = parts(current);
    if(a.empty()) return false;
    const size_t n = std::max(a.size(), b.size());
    a.resize(n, 0);
    b.resize(n, 0);
    return a > b;
}

QString releasesUrl() { return Repository + "/releases"_L1; }

bool UpdateCheck::enabled() {
    QSettings settings;
    settings.beginGroup(Group);
    return settings.value(u"check"_s, true).toBool();
}

void UpdateCheck::setEnabled(bool on) {
    QSettings settings;
    settings.beginGroup(Group);
    settings.setValue(u"check"_s, on);
}

UpdateCheck::UpdateCheck(QObject* parent)
    : QObject{parent}
    , net_{new QNetworkAccessManager{this}} { }

void UpdateCheck::start() {
    QString address = qEnvironmentVariable("GGEASY_UPDATE_URL");
    if(address.isEmpty())
        address = QString{Repository + "/releases/latest"_L1}
                      .replace("https://github.com/"_L1, "https://api.github.com/repos/"_L1);
    QNetworkRequest req{QUrl{address}};
    req.setRawHeader("Accept"_ba, "application/vnd.github+json"_ba);
    // Только имя программы и версия: GitHub отвергает запросы без User-Agent.
    req.setHeader(QNetworkRequest::UserAgentHeader, QString{u"GGEasy/"_s + qApp->applicationVersion()});
    req.setTransferTimeout(15'000);
    QNetworkReply* reply = net_->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        Result res;
        const QByteArray body = reply->readAll();
        if(reply->error() != QNetworkReply::NoError) {
            res.error = reply->errorString();
            // Отказ (часовой лимит запросов) GitHub объясняет в теле ответа.
            if(QString msg = QJsonDocument::fromJson(body).object().value("message"_L1).toString(); !msg.isEmpty())
                res.error = msg;
        } else {
            const QJsonObject obj = QJsonDocument::fromJson(body).object();
            res.tag = obj.value("tag_name"_L1).toString();
            res.url = obj.value("html_url"_L1).toString();
            if(res.url.isEmpty()) res.url = releasesUrl();
            res.ok = !res.tag.isEmpty();
            if(!res.ok) res.error = tr("no release in the reply");
            res.newer = res.ok && isNewerVersion(res.tag, qApp->applicationVersion());
        }
        emit finished(res);
    });
}

#include "moc_updatecheck.cpp"
