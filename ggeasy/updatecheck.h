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
#pragma once
// Есть ли GGEasy новее? У GitHub спрашивается последний выпуск (пре-релизы
// вроде `continuous` не в счёт), его тег сравнивается с версией сборки.
// Зовётся при запуске (сообщение со ссылкой, один раз на выпуск) и из
// «О программе».
#include <QObject>
#include <QString>

class QNetworkAccessManager;

// Выпуск `tag` ("0.9.8", "v1.2.1") новее версии `current` ("0.9.7.5")?
// Недостающие части считаются нулями.
bool isNewerVersion(const QString& tag, const QString& current);

// Страница всех выпусков.
QString releasesUrl();

class UpdateCheck : public QObject {
    Q_OBJECT
public:
    struct Result {
        bool ok{};     // GitHub ответил
        bool newer{};  // его последний выпуск новее этой сборки
        QString tag;   // тег последнего выпуска
        QString url;   // его страница
        QString error; // почему проверка не удалась
    };

    explicit UpdateCheck(QObject* parent = nullptr);
    // Один запрос, затем finished(). GGEASY_UPDATE_URL подменяет адрес
    // (проверка: file:// с готовым ответом).
    void start();

    // Настройка «проверять при запуске» (по умолчанию да).
    static bool enabled();
    static void setEnabled(bool on);

signals:
    void finished(const UpdateCheck::Result& result);

private:
    QNetworkAccessManager* net_;
};
