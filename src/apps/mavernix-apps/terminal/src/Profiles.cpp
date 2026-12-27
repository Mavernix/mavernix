#include "Profiles.h"

#include "AquaTheme.h"

#include <QSettings>

static const QColor kMacAnsi[16] = {
    {0, 0, 0},       {194, 54, 33},  {37, 188, 36},  {173, 173, 39}, {73, 46, 225},  {211, 56, 211}, {51, 187, 200}, {203, 204, 205},
    {129, 131, 131}, {252, 57, 31},  {49, 231, 34},  {234, 236, 35}, {88, 51, 255},  {249, 53, 248}, {20, 240, 240}, {233, 235, 235},
};

QFont Profile::font() const
{
    QFont f(fontFamily);
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPixelSize(qMax(6, qRound(fontPointSize * 1.2)));
    f.setStyleStrategy(antialias ? QFont::PreferAntialias : QFont::NoAntialias);
    f.setKerning(false);
    return f;
}

Profile Profile::resolved() const
{
    Profile p = *this;
    if (builtIn && name == QLatin1String("Basic") && Aqua::Theme::dark()) {
        p.background = QColor(30, 30, 30);
        p.text = QColor(235, 235, 235);
        p.boldText = QColor(255, 255, 255);
        p.selection = QColor(70, 90, 130);
        p.cursor = QColor(180, 180, 180);
    }
    return p;
}

QList<Profile> Profiles::builtIns()
{
    auto make = [](const char *name, QColor bg, QColor fg, QColor bold, QColor sel, QColor cursor) {
        Profile p;
        p.name = QString::fromLatin1(name);
        p.background = bg;
        p.text = fg;
        p.boldText = bold;
        p.selection = sel;
        p.cursor = cursor;
        for (int i = 0; i < 16; ++i)
            p.ansi[i] = kMacAnsi[i];
        p.fontFamily = Aqua::firstInstalled({QStringLiteral("Monaco"), QStringLiteral("Menlo"), QStringLiteral("DejaVu Sans Mono"),
                                             QStringLiteral("Liberation Mono"), QStringLiteral("Noto Sans Mono")},
                                            QStringLiteral("Monospace"));
        p.builtIn = true;
        return p;
    };
    QList<Profile> l;
    l << make("Basic", Qt::white, Qt::black, Qt::black, QColor(181, 213, 255), QColor(146, 146, 146));
    l << make("Grass", QColor(19, 119, 61), QColor(255, 240, 165), QColor(255, 182, 61), QColor(182, 73, 38), QColor(142, 40, 0));
    l << make("Homebrew", Qt::black, QColor(40, 254, 20), QColor(40, 254, 20), QColor(8, 59, 255), QColor(56, 254, 39));
    l << make("Man Page", QColor(254, 244, 156), Qt::black, Qt::black, QColor(164, 204, 255), QColor(127, 127, 127));
    l << make("Novel", QColor(223, 219, 195), QColor(59, 35, 34), QColor(139, 0, 0), QColor(164, 163, 144), QColor(58, 35, 34));
    l << make("Ocean", QColor(34, 79, 188), Qt::white, Qt::white, QColor(33, 109, 255), QColor(127, 127, 127));
    l << make("Pro", Qt::black, QColor(242, 242, 242), Qt::white, QColor(65, 65, 65), QColor(77, 77, 77));
    l << make("Red Sands", QColor(122, 37, 30), QColor(215, 201, 167), QColor(223, 189, 34), QColor(60, 25, 22), Qt::white);
    l << make("Silver Aerogel", QColor(146, 146, 146), Qt::black, Qt::white, QColor(194, 194, 194), QColor(209, 209, 209));
    return l;
}

Profiles &Profiles::instance()
{
    static Profiles p;
    return p;
}

Profiles::Profiles()
{
    load();
}

static QString colorKey(const QColor &c)
{
    return c.name(QColor::HexRgb);
}

void Profiles::load()
{
    m_list = builtIns();
    QSettings s;
    s.beginGroup(QStringLiteral("Profiles"));
    for (const QString &name : s.childGroups()) {
        s.beginGroup(name);
        Profile p;
        int idx = -1;
        for (int i = 0; i < m_list.size(); ++i)
            if (m_list[i].name == name)
                idx = i;
        if (idx >= 0)
            p = m_list[idx];
        else
            p = builtIns().first();
        p.name = name;
        p.builtIn = idx >= 0;
        auto col = [&](const char *k, QColor &c) {
            const QString v = s.value(QString::fromLatin1(k)).toString();
            if (!v.isEmpty())
                c = QColor(v);
        };
        col("Background", p.background);
        col("Text", p.text);
        col("BoldText", p.boldText);
        col("Selection", p.selection);
        col("Cursor", p.cursor);
        for (int i = 0; i < 16; ++i)
            col(QStringLiteral("Ansi%1").arg(i).toLatin1().constData(), p.ansi[i]);
        p.fontFamily = s.value(QStringLiteral("FontFamily"), p.fontFamily).toString();
        p.fontPointSize = s.value(QStringLiteral("FontSize"), p.fontPointSize).toReal();
        p.antialias = s.value(QStringLiteral("Antialias"), p.antialias).toBool();
        p.boldFonts = s.value(QStringLiteral("BoldFonts"), p.boldFonts).toBool();
        p.brightBold = s.value(QStringLiteral("BrightBold"), p.brightBold).toBool();
        p.blinkCursor = s.value(QStringLiteral("BlinkCursor"), p.blinkCursor).toBool();
        p.cursorShape = Profile::CursorShape(s.value(QStringLiteral("CursorShape"), int(p.cursorShape)).toInt());
        p.columns = s.value(QStringLiteral("Columns"), p.columns).toInt();
        p.rows = s.value(QStringLiteral("Rows"), p.rows).toInt();
        p.scrollback = s.value(QStringLiteral("Scrollback"), p.scrollback).toInt();
        p.onExit = Profile::ExitAction(s.value(QStringLiteral("OnExit"), int(p.onExit)).toInt());
        p.command = s.value(QStringLiteral("Command"), p.command).toString();
        p.audibleBell = s.value(QStringLiteral("AudibleBell"), p.audibleBell).toBool();
        p.visualBell = s.value(QStringLiteral("VisualBell"), p.visualBell).toBool();
        p.optionAsMeta = s.value(QStringLiteral("OptionAsMeta"), p.optionAsMeta).toBool();
        p.termType = s.value(QStringLiteral("TermType"), p.termType).toString();
        p.titleProcess = s.value(QStringLiteral("TitleProcess"), p.titleProcess).toBool();
        p.titleShell = s.value(QStringLiteral("TitleShell"), p.titleShell).toBool();
        p.titleSize = s.value(QStringLiteral("TitleSize"), p.titleSize).toBool();
        p.titleTty = s.value(QStringLiteral("TitleTty"), p.titleTty).toBool();
        p.customTitle = s.value(QStringLiteral("CustomTitle"), p.customTitle).toString();
        s.endGroup();
        if (idx >= 0)
            m_list[idx] = p;
        else
            m_list << p;
    }
}

QStringList Profiles::names() const
{
    QStringList n;
    for (const Profile &p : m_list)
        n << p.name;
    return n;
}

Profile Profiles::get(const QString &name) const
{
    for (const Profile &p : m_list)
        if (p.name == name)
            return p;
    for (const Profile &p : m_list)
        if (p.name == defaultName())
            return p;
    return m_list.first();
}

void Profiles::set(const Profile &p)
{
    bool found = false;
    for (Profile &q : m_list)
        if (q.name == p.name) {
            q = p;
            found = true;
        }
    if (!found)
        m_list << p;
    QSettings s;
    s.beginGroup(QStringLiteral("Profiles"));
    s.beginGroup(p.name);
    s.setValue(QStringLiteral("Background"), colorKey(p.background));
    s.setValue(QStringLiteral("Text"), colorKey(p.text));
    s.setValue(QStringLiteral("BoldText"), colorKey(p.boldText));
    s.setValue(QStringLiteral("Selection"), colorKey(p.selection));
    s.setValue(QStringLiteral("Cursor"), colorKey(p.cursor));
    for (int i = 0; i < 16; ++i)
        s.setValue(QStringLiteral("Ansi%1").arg(i), colorKey(p.ansi[i]));
    s.setValue(QStringLiteral("FontFamily"), p.fontFamily);
    s.setValue(QStringLiteral("FontSize"), p.fontPointSize);
    s.setValue(QStringLiteral("Antialias"), p.antialias);
    s.setValue(QStringLiteral("BoldFonts"), p.boldFonts);
    s.setValue(QStringLiteral("BrightBold"), p.brightBold);
    s.setValue(QStringLiteral("BlinkCursor"), p.blinkCursor);
    s.setValue(QStringLiteral("CursorShape"), int(p.cursorShape));
    s.setValue(QStringLiteral("Columns"), p.columns);
    s.setValue(QStringLiteral("Rows"), p.rows);
    s.setValue(QStringLiteral("Scrollback"), p.scrollback);
    s.setValue(QStringLiteral("OnExit"), int(p.onExit));
    s.setValue(QStringLiteral("Command"), p.command);
    s.setValue(QStringLiteral("AudibleBell"), p.audibleBell);
    s.setValue(QStringLiteral("VisualBell"), p.visualBell);
    s.setValue(QStringLiteral("OptionAsMeta"), p.optionAsMeta);
    s.setValue(QStringLiteral("TermType"), p.termType);
    s.setValue(QStringLiteral("TitleProcess"), p.titleProcess);
    s.setValue(QStringLiteral("TitleShell"), p.titleShell);
    s.setValue(QStringLiteral("TitleSize"), p.titleSize);
    s.setValue(QStringLiteral("TitleTty"), p.titleTty);
    s.setValue(QStringLiteral("CustomTitle"), p.customTitle);
    emit changed(p.name);
}

void Profiles::remove(const QString &name)
{
    for (int i = 0; i < m_list.size(); ++i)
        if (m_list[i].name == name && !m_list[i].builtIn)
            m_list.removeAt(i--);
    QSettings s;
    s.remove(QStringLiteral("Profiles/") + name);
    load();
    emit changed(name);
}

QString Profiles::defaultName() const
{
    return QSettings().value(QStringLiteral("DefaultProfile"), QStringLiteral("Basic")).toString();
}

void Profiles::setDefaultName(const QString &name)
{
    QSettings().setValue(QStringLiteral("DefaultProfile"), name);
    emit changed(name);
}

QString Profiles::startupName() const
{
    return QSettings().value(QStringLiteral("StartupProfile"), defaultName()).toString();
}

void Profiles::setStartupName(const QString &name)
{
    QSettings().setValue(QStringLiteral("StartupProfile"), name);
}
