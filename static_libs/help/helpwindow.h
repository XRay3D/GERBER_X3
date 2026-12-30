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
#include "helpdoc.h"
#include "helpsearch.h"

#include <QHash>
#include <QImage>
#include <QMainWindow>
#include <QPointer>

class QLineEdit;
class QSplitter;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace Help {

class Browser;

// Окно справки: слева содержание всех модулей (группа -> модуль -> страница
// -> разделы) и поиск по всей справке, справа страница.
class Window final : public QMainWindow {
    Q_OBJECT
public:
    // Окно одно на программу: создаётся при показе, при закрытии удаляется.
    static Window* instance(QWidget* parent = nullptr);
    ~Window() override;

    void open(const QString& topic);
    QString currentTopic() const;
    Browser* browser() const { return ui.browser; }
    void search(const QString& text); // как набрать в поле поиска

    static QString title;
    static QString startTopic;

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    explicit Window(QWidget* mainWindow);
    void buildContents();
    void prepareDocument();
    void fitImages();
    void syncContents();
    void runSearch();
    void highlight();
    void findNext(bool backward);
    void setSideVisible(bool visible);
    void message(const QString& text);
    void stayUsable();
    void setOwner(QWidget* owner);
    const Section* sectionAt(int position) const;

    struct {
        Browser* browser;
        QSplitter* splitter;
        QTabWidget* sideTabs;
        QTreeWidget* contents;
        QLineEdit* searchEdit;
        QTreeWidget* searchResults;
        QAction* sideAction;
    } ui{};

    std::vector<Section> sections_;          // разделы открытой страницы
    QHash<QString, QTreeWidgetItem*> items_; // "модуль/страница#якорь" -> пункт содержания
    Query query_;
    QList<std::pair<int, int>> found_;        // вхождения запроса на открытой странице
    QHash<QString, QImage> originals_;       // снимки в исходном размере (2x)
    QPointer<QWidget> mainWindow_;           // главное окно программы: справка закрывается вместе с ним
    qreal lastDpr_{};
    int preparedRevision_{-1};
    // Открытая страница. browser->source() о ней узнаёт только после sourceChanged.
    QUrl shown_;
};

} // namespace Help
