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
#pragma once
#include <QTextBrowser>
#include <functional>

namespace Help {

// Страница справки: markdown через Help::preprocess, снимки с плотностью 2,
// значки .svg -- из темы. Темы "help:" переводит в адреса страниц, внешние
// ссылки отдаёт системе, о битых -- сообщает brokenLink вместо пустой страницы.
class Browser final : public QTextBrowser {
    Q_OBJECT
public:
    // Снимки окон в doc/*/images сняты с масштабом 2.
    static constexpr qreal ImageScale = 2.0;
    // Значки кнопок в тексте (<img … width="16" height="16">).
    static constexpr int IconSize = 16;

    explicit Browser(QWidget* parent = nullptr);
    std::function<void()> resized;

    QVariant loadResource(int type, const QUrl& name) override;
    QString localPath(const QUrl& name) const;

signals:
    void brokenLink(const QString& target);

protected:
    void doSetSource(const QUrl& name, QTextDocument::ResourceType type) override;
    void resizeEvent(QResizeEvent* event) override;
};

} // namespace Help
