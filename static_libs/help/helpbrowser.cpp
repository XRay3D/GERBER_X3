/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "helpbrowser.h"
#include "helpdoc.h"
#include "helpregistry.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QIcon>
#include <QImage>

using namespace Qt::Literals;

namespace Help {

Browser::Browser(QWidget* parent)
    : QTextBrowser{parent} {
    // Внешние ссылки открываем сами (doSetSource): иначе QTextBrowser отдал бы
    // системе и "help:".
    setOpenExternalLinks(false);
    setOpenLinks(true);
}

QString Browser::localPath(const QUrl& name) const {
    // относительные имена -- от каталога документа (source() во время загрузки ещё пуст)
    return Help::localPath(name.isRelative() ? document()->baseUrl().resolved(name) : name);
}

QVariant Browser::loadResource(int type, const QUrl& name) {
    if(type == QTextDocument::MarkdownResource)
        return preprocess(QTextBrowser::loadResource(type, name).toString());
    if(type != QTextDocument::ImageResource)
        return QTextBrowser::loadResource(type, name);
    const QString path = localPath(name);
    if(path.endsWith(".svg"_L1)) {
        // Значок кнопки -- из текущей темы (светлой или тёмной), файл -- запасной вариант.
        QIcon icon = QIcon::fromTheme(QFileInfo{path}.completeBaseName());
        if(icon.isNull()) icon = QIcon{path};
        return icon.pixmap(QSize{IconSize, IconSize}, devicePixelRatioF());
    }
    QImage image{path};
    image.setDevicePixelRatio(ImageScale);
    return image;
}

void Browser::doSetSource(const QUrl& name, QTextDocument::ResourceType type) {
    QUrl url = name;
    if(url.scheme() == "help"_L1) {
        url = Registry::instance().url(name.toDisplayString());
        if(!url.isValid()) {
            emit brokenLink(name.toDisplayString());
            return;
        }
    } else if(!url.isRelative() && url.scheme() != "qrc"_L1 && url.scheme() != "file"_L1) {
        QDesktopServices::openUrl(url); // http(s), mailto
        return;
    }
    if(const QUrl target = url.isRelative() ? source().resolved(url) : url;
        !target.path().isEmpty() && target.adjusted(QUrl::RemoveFragment) != source().adjusted(QUrl::RemoveFragment)
        && !QFileInfo::exists(Help::localPath(target))) {
        emit brokenLink(name.toDisplayString());
        return;
    }
    QTextBrowser::doSetSource(url, type);
}

void Browser::resizeEvent(QResizeEvent* event) {
    QTextBrowser::resizeEvent(event);
    if(resized) resized();
}

} // namespace Help

#include "moc_helpbrowser.cpp"
