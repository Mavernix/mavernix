#pragma once

#include <QHash>
#include <QJsonObject>
#include <QPixmap>
#include <QScrollArea>
#include <functional>

class QNetworkAccessManager;
class QVBoxLayout;
class QLabel;

class StorePage : public QScrollArea {
    Q_OBJECT
public:
    enum Page { ForYou = 1, Browse, Radio, Store };
    explicit StorePage(QWidget *parent = nullptr);
    void showPage(Page page);
    void search(const QString &term);

private:
    struct Tile {
        QString type, id, title, subtitle, art;
    };
    void clear(const QString &message = QString());
    void addSection(const QString &title, const QVector<Tile> &tiles);
    void withStorefront(const std::function<void(const QString &)> &then);
    static QVector<Tile> tiles(const QJsonArray &data);

    QWidget *m_body;
    QVBoxLayout *m_layout;
    QNetworkAccessManager *m_net;
    QString m_storefront;
    Page m_page = ForYou;
    int m_serial = 0;
    QHash<QString, QPixmap> m_art;
};
