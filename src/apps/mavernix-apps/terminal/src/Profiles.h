#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>
#include <QStringList>

struct Profile {
    enum CursorShape { Block, Underline, Bar };
    enum ExitAction { CloseAlways, CloseIfClean, DontClose };

    QString name;
    QColor background, text, boldText, selection, cursor;
    QColor ansi[16];
    QString fontFamily;
    qreal fontPointSize = 10;
    bool antialias = true;
    bool boldFonts = true;
    bool brightBold = true;
    bool blinkCursor = false;
    CursorShape cursorShape = Block;
    int columns = 80, rows = 24;
    int scrollback = 10000;
    ExitAction onExit = CloseIfClean;
    QString command;
    bool audibleBell = true, visualBell = true;
    bool optionAsMeta = true;
    QString termType = QStringLiteral("xterm-256color");
    bool titleProcess = true, titleShell = false, titleSize = true, titleTty = false;
    QString customTitle = QStringLiteral("Terminal");
    bool builtIn = false;

    QFont font() const;
    Profile resolved() const;
};

class Profiles : public QObject {
    Q_OBJECT
public:
    static Profiles &instance();

    QStringList names() const;
    Profile get(const QString &name) const;
    void set(const Profile &p);
    void remove(const QString &name);
    QString defaultName() const;
    void setDefaultName(const QString &name);
    QString startupName() const;
    void setStartupName(const QString &name);

    static QList<Profile> builtIns();

signals:
    void changed(const QString &name);

private:
    Profiles();
    void load();
    QList<Profile> m_list;
};
