#include "FontStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QProcess>
#include <QRawFont>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

static const char *kFormat = "%{family[0]}\\t%{style[0]}\\t%{file}\\t%{index}\\t%{fontformat}\\t%{spacing}\\t%{lang}\\t%{weight}\\t%{slant}\\t%{fullname[0]}\\n";

static QString userFontDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/fonts");
}

static QString rejectFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/fontconfig/conf.d/90-mavernix-font-book.conf");
}

static int firstInt(const QString &s, int fallback)
{
    QString t = s;
    t.remove(QLatin1Char('['));
    bool ok = false;
    const int v = qRound(t.section(QLatin1Char(' '), 0, 0).toDouble(&ok));
    return ok ? v : fallback;
}

static QList<Face> parse(const QByteArray &out)
{
    QList<Face> faces;
    const QString home = QDir::homePath() + QLatin1Char('/');
    for (const QByteArray &line : out.split('\n')) {
        const QStringList f = QString::fromUtf8(line).split(QLatin1Char('\t'));
        if (f.size() < 10 || f[0].isEmpty())
            continue;
        Face face;
        face.family = f[0];
        face.style = f[1].isEmpty() ? QStringLiteral("Regular") : f[1];
        face.file = f[2];
        face.index = f[3].toInt();
        face.format = f[4];
        face.mono = f[5].toInt() >= 90;
        face.langs = f[6].split(QLatin1Char('|'), Qt::SkipEmptyParts);
        face.weight = firstInt(f[7], 80);
        face.slant = firstInt(f[8], 0);
        face.fullName = f[9].isEmpty() ? face.family + QLatin1Char(' ') + face.style : f[9];
        face.user = face.file.startsWith(home);
        faces << face;
    }
    return faces;
}

QString styleOrder(const Face &f)
{
    const int w = f.weight == 80 ? 0 : f.weight < 80 ? 1000 - (80 - f.weight) : 1000 + f.weight;
    return QStringLiteral("%1-%2-%3").arg(w, 5, 10, QLatin1Char('0')).arg(f.slant, 4, 10, QLatin1Char('0')).arg(f.style);
}

FontStore &FontStore::instance()
{
    static FontStore s;
    return s;
}

FontStore::FontStore()
{
    const QStringList d = QSettings().value(QStringLiteral("DisabledFiles")).toStringList();
    m_disabledFiles = QSet<QString>(d.begin(), d.end());
    loadCollections();
    reload();
}

QList<Face> FontStore::query(const QString &file)
{
    QProcess p;
    p.start(QStringLiteral("fc-query"), {QStringLiteral("--format=") + QString::fromLatin1(kFormat), file});
    if (!p.waitForFinished(5000))
        return {};
    QList<Face> faces = parse(p.readAllStandardOutput());
    if (faces.isEmpty()) {
        const int id = QFontDatabase::addApplicationFont(file);
        for (const QString &fam : QFontDatabase::applicationFontFamilies(id))
            for (const QString &st : QFontDatabase::styles(fam)) {
                Face f;
                f.family = fam;
                f.style = st;
                f.file = file;
                f.fullName = fam + QLatin1Char(' ') + st;
                f.format = QFileInfo(file).suffix().toUpper();
                f.weight = QFontDatabase::weight(fam, st) >= 700 ? 200 : 80;
                f.slant = QFontDatabase::italic(fam, st) ? 100 : 0;
                faces << f;
            }
    }
    return faces;
}

void FontStore::reload()
{
    m_faces.clear();
    QProcess p;
    p.start(QStringLiteral("fc-list"), {QStringLiteral("--format=") + QString::fromLatin1(kFormat)});
    if (p.waitForFinished(15000))
        m_faces = parse(p.readAllStandardOutput());
    if (m_faces.isEmpty()) {
        for (const QString &fam : QFontDatabase::families())
            for (const QString &st : QFontDatabase::styles(fam)) {
                Face f;
                f.family = fam;
                f.style = st;
                f.fullName = fam + QLatin1Char(' ') + st;
                f.mono = QFontDatabase::isFixedPitch(fam, st);
                f.weight = QFontDatabase::weight(fam, st) >= 700 ? 200 : 80;
                f.slant = QFontDatabase::italic(fam, st) ? 100 : 0;
                m_faces << f;
            }
    }
    QSet<QString> seen;
    for (const Face &f : std::as_const(m_faces))
        seen.insert(f.file);
    for (const QString &file : std::as_const(m_disabledFiles)) {
        if (seen.contains(file) || !QFileInfo::exists(file))
            continue;
        for (Face f : query(file)) {
            f.user = file.startsWith(QDir::homePath() + QLatin1Char('/'));
            m_faces << f;
        }
    }
    for (Face &f : m_faces)
        f.enabled = !m_disabledFiles.contains(f.file);
    QHash<QString, int> count;
    for (const Face &f : std::as_const(m_faces))
        if (f.enabled)
            ++count[f.family + QLatin1Char('\n') + f.style];
    for (Face &f : m_faces)
        f.duplicate = f.enabled && count.value(f.family + QLatin1Char('\n') + f.style) > 1;
    std::sort(m_faces.begin(), m_faces.end(), [](const Face &a, const Face &b) {
        const int c = QString::localeAwareCompare(a.family, b.family);
        return c != 0 ? c < 0 : styleOrder(a) < styleOrder(b);
    });
    m_byFamily.clear();
    m_families.clear();
    for (int i = 0; i < m_faces.size(); ++i) {
        const QString &fam = m_faces[i].family;
        if (!m_byFamily.contains(fam))
            m_families << fam;
        m_byFamily[fam] << i;
    }
    emit changed();
}

bool FontStore::familyEnabled(const QString &family) const
{
    for (int i : m_byFamily.value(family))
        if (m_faces[i].enabled)
            return true;
    return false;
}

bool FontStore::familyHasDuplicates(const QString &family) const
{
    for (int i : m_byFamily.value(family))
        if (m_faces[i].duplicate)
            return true;
    return false;
}

QStringList FontStore::libraries()
{
    return {QStringLiteral("All Fonts"), QStringLiteral("English"), QStringLiteral("User"), QStringLiteral("Computer")};
}

static const QHash<QString, QStringList> &nameRules()
{
    static const QHash<QString, QStringList> r{
        {QStringLiteral("classic"),
         {QStringLiteral("Baskerville"), QStringLiteral("Bodoni"), QStringLiteral("Didot"), QStringLiteral("Garamond"), QStringLiteral("Caslon"),
          QStringLiteral("Times"), QStringLiteral("Georgia"), QStringLiteral("Palatino"), QStringLiteral("Book Antiqua"), QStringLiteral("Bookman"),
          QStringLiteral("Century"), QStringLiteral("Cochin"), QStringLiteral("Hoefler"), QStringLiteral("Libertin"), QStringLiteral("TeX Gyre Pagella"),
          QStringLiteral("TeX Gyre Termes"), QStringLiteral("TeX Gyre Bonum"), QStringLiteral("TeX Gyre Schola"), QStringLiteral("Nimbus Roman"),
          QStringLiteral("Liberation Serif"), QStringLiteral("DejaVu Serif"), QStringLiteral("Noto Serif"), QStringLiteral("P052"),
          QStringLiteral("C059"), QStringLiteral("Crimson"), QStringLiteral("Gentium"), QStringLiteral("Big Caslon")}},
        {QStringLiteral("fun"),
         {QStringLiteral("Comic"), QStringLiteral("Marker"), QStringLiteral("Chalk"), QStringLiteral("Papyrus"), QStringLiteral("Brush"),
          QStringLiteral("Zapfino"), QStringLiteral("Party"), QStringLiteral("Jokerman"), QStringLiteral("Herculanum"), QStringLiteral("Kalam"),
          QStringLiteral("Pacifico"), QStringLiteral("Lobster"), QStringLiteral("Indie Flower"), QStringLiteral("Z003"), QStringLiteral("Chancery"),
          QStringLiteral("Purisa"), QStringLiteral("Handwriting"), QStringLiteral("Felt")}},
        {QStringLiteral("modern"),
         {QStringLiteral("Futura"), QStringLiteral("Gill Sans"), QStringLiteral("Helvetica Neue"), QStringLiteral("Optima"), QStringLiteral("Avenir"),
          QStringLiteral("Ubuntu"), QStringLiteral("Cantarell"), QStringLiteral("Inter"), QStringLiteral("Roboto"), QStringLiteral("Open Sans"),
          QStringLiteral("Source Sans"), QStringLiteral("Fira Sans"), QStringLiteral("Lato"), QStringLiteral("Montserrat"), QStringLiteral("Raleway"),
          QStringLiteral("URW Gothic"), QStringLiteral("DejaVu Sans"), QStringLiteral("Liberation Sans"), QStringLiteral("Nimbus Sans"),
          QStringLiteral("Noto Sans")}},
        {QStringLiteral("pdf"),
         {QStringLiteral("Courier"), QStringLiteral("Helvetica"), QStringLiteral("Times"), QStringLiteral("Symbol"), QStringLiteral("Zapf Dingbats"),
          QStringLiteral("Nimbus Mono"), QStringLiteral("Nimbus Sans"), QStringLiteral("Nimbus Roman"), QStringLiteral("Standard Symbols"),
          QStringLiteral("D050000L"), QStringLiteral("Liberation Mono"), QStringLiteral("Liberation Sans"), QStringLiteral("Liberation Serif")}},
        {QStringLiteral("web"),
         {QStringLiteral("Arial"), QStringLiteral("Courier New"), QStringLiteral("Georgia"), QStringLiteral("Times New Roman"),
          QStringLiteral("Trebuchet"), QStringLiteral("Verdana"), QStringLiteral("Comic Sans"), QStringLiteral("Impact"), QStringLiteral("Webdings"),
          QStringLiteral("Andale Mono"), QStringLiteral("Liberation"), QStringLiteral("DejaVu Sans"), QStringLiteral("Tinos"), QStringLiteral("Arimo"),
          QStringLiteral("Cousine")}},
    };
    return r;
}

bool FontStore::matchesRule(const QString &rule, const QString &family) const
{
    if (rule.isEmpty())
        return false;
    if (rule == QLatin1String("mono")) {
        for (int i : m_byFamily.value(family))
            if (m_faces[i].mono)
                return true;
        return false;
    }
    if (rule.startsWith(QLatin1String("lang:"))) {
        const QString lang = rule.mid(5);
        const QList<int> faces = m_byFamily.value(family);
        if (faces.isEmpty())
            return false;
        const QStringList &langs = m_faces[faces.first()].langs;
        return std::any_of(langs.begin(), langs.end(), [&](const QString &l) { return l == lang || l.startsWith(lang + QLatin1Char('-')); });
    }
    if (rule.startsWith(QLatin1String("names:"))) {
        if (family.contains(QLatin1String("CJK")))
            return false;
        for (const QString &n : nameRules().value(rule.mid(6)))
            if (family.startsWith(n, Qt::CaseInsensitive))
                return true;
    }
    return false;
}

void FontStore::loadCollections()
{
    QSettings s;
    const int n = s.beginReadArray(QStringLiteral("Collections"));
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        Collection c;
        c.name = s.value(QStringLiteral("name")).toString();
        c.rule = s.value(QStringLiteral("rule")).toString();
        c.added = s.value(QStringLiteral("added")).toStringList();
        c.removed = s.value(QStringLiteral("removed")).toStringList();
        if (!c.name.isEmpty())
            m_collections << c;
    }
    s.endArray();
    if (n == 0 && !s.value(QStringLiteral("CollectionsInitialised")).toBool()) {
        const QList<QPair<QString, QString>> defaults{
            {QStringLiteral("Chinese"), QStringLiteral("lang:zh")},     {QStringLiteral("Classic"), QStringLiteral("names:classic")},
            {QStringLiteral("Fixed Width"), QStringLiteral("mono")},    {QStringLiteral("Fun"), QStringLiteral("names:fun")},
            {QStringLiteral("Japanese"), QStringLiteral("lang:ja")},    {QStringLiteral("Korean"), QStringLiteral("lang:ko")},
            {QStringLiteral("Modern"), QStringLiteral("names:modern")}, {QStringLiteral("PDF"), QStringLiteral("names:pdf")},
            {QStringLiteral("Web"), QStringLiteral("names:web")},
        };
        for (const auto &d : defaults)
            m_collections << Collection{d.first, d.second, {}, {}};
    }
}

void FontStore::saveCollections() const
{
    QSettings s;
    s.setValue(QStringLiteral("CollectionsInitialised"), true);
    s.beginWriteArray(QStringLiteral("Collections"), m_collections.size());
    for (int i = 0; i < m_collections.size(); ++i) {
        s.setArrayIndex(i);
        const Collection &c = m_collections[i];
        s.setValue(QStringLiteral("name"), c.name);
        s.setValue(QStringLiteral("rule"), c.rule);
        s.setValue(QStringLiteral("added"), c.added);
        s.setValue(QStringLiteral("removed"), c.removed);
    }
    s.endArray();
}

bool FontStore::isSmart(const QString &name) const
{
    for (const Collection &c : m_collections)
        if (c.name == name)
            return c.rule == QLatin1String("mono");
    return false;
}

QStringList FontStore::collectionNames() const
{
    QStringList out;
    for (const Collection &c : m_collections)
        out << c.name;
    return out;
}

bool FontStore::isCollection(const QString &name) const
{
    return collectionNames().contains(name);
}

QStringList FontStore::familiesIn(const QString &name) const
{
    QStringList out;
    if (name == QLatin1String("All Fonts") || name.isEmpty())
        return m_families;
    if (name == QLatin1String("English")) {
        for (const QString &f : m_families)
            if (matchesRule(QStringLiteral("lang:en"), f))
                out << f;
        return out;
    }
    if (name == QLatin1String("User") || name == QLatin1String("Computer")) {
        const bool user = name == QLatin1String("User");
        for (const QString &f : m_families) {
            const QList<int> faces = m_byFamily.value(f);
            if (std::any_of(faces.begin(), faces.end(), [&](int i) { return m_faces[i].user == user; }))
                out << f;
        }
        return out;
    }
    for (const Collection &c : m_collections) {
        if (c.name != name)
            continue;
        for (const QString &f : m_families)
            if ((c.added.contains(f) || matchesRule(c.rule, f)) && !c.removed.contains(f))
                out << f;
    }
    return out;
}

QString FontStore::newCollection(const QString &base)
{
    QString name = base;
    for (int n = 2; isCollection(name) || libraries().contains(name); ++n)
        name = QStringLiteral("%1 %2").arg(base).arg(n);
    m_collections << Collection{name, QString(), {}, {}};
    saveCollections();
    emit changed();
    return name;
}

void FontStore::renameCollection(const QString &from, const QString &to)
{
    if (to.trimmed().isEmpty() || isCollection(to) || libraries().contains(to))
        return;
    for (Collection &c : m_collections)
        if (c.name == from)
            c.name = to.trimmed();
    saveCollections();
    emit changed();
}

void FontStore::deleteCollection(const QString &name)
{
    m_collections.erase(std::remove_if(m_collections.begin(), m_collections.end(), [&](const Collection &c) { return c.name == name; }),
                        m_collections.end());
    saveCollections();
    emit changed();
}

void FontStore::addToCollection(const QString &name, const QStringList &families)
{
    for (Collection &c : m_collections)
        if (c.name == name)
            for (const QString &f : families) {
                c.removed.removeAll(f);
                if (!c.added.contains(f))
                    c.added << f;
            }
    saveCollections();
    emit changed();
}

void FontStore::removeFromCollection(const QString &name, const QStringList &families)
{
    for (Collection &c : m_collections)
        if (c.name == name)
            for (const QString &f : families) {
                c.added.removeAll(f);
                if (matchesRule(c.rule, f) && !c.removed.contains(f))
                    c.removed << f;
            }
    saveCollections();
    emit changed();
}

void FontStore::writeRejectFile() const
{
    const QString path = rejectFile();
    if (m_disabledFiles.isEmpty()) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    QByteArray xml = "<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"fonts.dtd\">\n"
                     "<!-- Written by Font Book: fonts turned off. -->\n<fontconfig>\n  <selectfont>\n    <rejectfont>\n";
    QStringList files(m_disabledFiles.begin(), m_disabledFiles.end());
    files.sort();
    for (const QString &file : files)
        xml += "      <glob>" + file.toHtmlEscaped().toUtf8() + "</glob>\n";
    xml += "    </rejectfont>\n  </selectfont>\n</fontconfig>\n";
    f.write(xml);
}

void FontStore::setEnabled(const QStringList &families, bool on)
{
    for (const QString &fam : families)
        for (int i : m_byFamily.value(fam)) {
            const QString &file = m_faces[i].file;
            if (file.isEmpty())
                continue;
            if (on)
                m_disabledFiles.remove(file);
            else
                m_disabledFiles.insert(file);
        }
    QSettings().setValue(QStringLiteral("DisabledFiles"), QStringList(m_disabledFiles.begin(), m_disabledFiles.end()));
    writeRejectFile();
    for (Face &f : m_faces)
        f.enabled = !m_disabledFiles.contains(f.file);
    emit changed();
}

QStringList FontStore::install(const QStringList &files, bool computer, QString *error)
{
    QStringList families;
    QStringList targets;
    if (computer) {
        const QString dir = QStringLiteral("/usr/local/share/fonts/mavernix");
        QStringList args{QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("mkdir -p \"$0\" && install -m 644 \"$@\" \"$0\""), dir};
        args += files;
        if (QProcess::execute(QStringLiteral("pkexec"), args) != 0) {
            if (error)
                *error = tr("You don't have permission to install fonts for all users.");
            return {};
        }
        for (const QString &f : files)
            targets << dir + QLatin1Char('/') + QFileInfo(f).fileName();
        QProcess::execute(QStringLiteral("fc-cache"), {QStringLiteral("-f"), dir});
    } else {
        const QString dir = userFontDir();
        QDir().mkpath(dir);
        for (const QString &f : files) {
            const QString to = dir + QLatin1Char('/') + QFileInfo(f).fileName();
            if (QFileInfo(f).absoluteFilePath() == QFileInfo(to).absoluteFilePath()) {
                targets << to;
                continue;
            }
            QFile::remove(to);
            if (!QFile::copy(f, to)) {
                if (error)
                    *error = tr("“%1” could not be copied to %2.").arg(QFileInfo(f).fileName(), dir);
                continue;
            }
            QFile(to).setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
            targets << to;
        }
        QProcess::execute(QStringLiteral("fc-cache"), {QStringLiteral("-f"), dir});
    }
    for (const QString &t : std::as_const(targets)) {
        m_disabledFiles.remove(t);
        const int id = QFontDatabase::addApplicationFont(t);
        const QStringList fams = QFontDatabase::applicationFontFamilies(id);
        if (!fams.isEmpty())
            m_loaded.insert(t, fams.first());
        for (const Face &f : query(t))
            if (!families.contains(f.family))
                families << f.family;
    }
    QSettings().setValue(QStringLiteral("DisabledFiles"), QStringList(m_disabledFiles.begin(), m_disabledFiles.end()));
    writeRejectFile();
    reload();
    return families;
}

bool FontStore::remove(const QStringList &families, QString *error)
{
    QStringList user, system;
    for (const QString &fam : families)
        for (int i : m_byFamily.value(fam)) {
            const QString &file = m_faces[i].file;
            if (file.isEmpty())
                continue;
            (m_faces[i].user ? user : system) << file;
        }
    user.removeDuplicates();
    system.removeDuplicates();
    bool ok = true;
    for (const QString &f : std::as_const(user)) {
        if (!QFile::moveToTrash(f) && !QFile::remove(f))
            ok = false;
        m_disabledFiles.remove(f);
    }
    if (!system.isEmpty()) {
        QStringList args{QStringLiteral("rm"), QStringLiteral("-f")};
        args += system;
        if (QProcess::execute(QStringLiteral("pkexec"), args) != 0)
            ok = false;
        for (const QString &f : std::as_const(system))
            if (!QFileInfo::exists(f))
                m_disabledFiles.remove(f);
    }
    if (!ok && error)
        *error = tr("Some fonts could not be removed. Fonts that came with the system need an administrator's password.");
    QSettings().setValue(QStringLiteral("DisabledFiles"), QStringList(m_disabledFiles.begin(), m_disabledFiles.end()));
    writeRejectFile();
    QProcess::execute(QStringLiteral("fc-cache"), {QStringLiteral("-f")});
    reload();
    return ok;
}

void FontStore::resolveDuplicates()
{
    QHash<QString, QList<int>> groups;
    for (int i = 0; i < m_faces.size(); ++i)
        if (m_faces[i].duplicate)
            groups[m_faces[i].family + QLatin1Char('\n') + m_faces[i].style] << i;
    for (const QList<int> &g : std::as_const(groups)) {
        int keep = g.first();
        for (int i : g)
            if (QFileInfo(m_faces[i].file).lastModified() > QFileInfo(m_faces[keep].file).lastModified())
                keep = i;
        for (int i : g)
            if (i != keep && !m_faces[i].file.isEmpty())
                m_disabledFiles.insert(m_faces[i].file);
    }
    QSettings().setValue(QStringLiteral("DisabledFiles"), QStringList(m_disabledFiles.begin(), m_disabledFiles.end()));
    writeRejectFile();
    for (Face &f : m_faces) {
        f.enabled = !m_disabledFiles.contains(f.file);
        if (!f.enabled)
            f.duplicate = false;
    }
    QHash<QString, int> count;
    for (const Face &f : std::as_const(m_faces))
        if (f.enabled)
            ++count[f.family + QLatin1Char('\n') + f.style];
    for (Face &f : m_faces)
        f.duplicate = f.enabled && count.value(f.family + QLatin1Char('\n') + f.style) > 1;
    emit changed();
}

static QFont::Weight qtWeight(int fc)
{
    if (fc <= 0)
        return QFont::Thin;
    if (fc <= 40)
        return QFont::ExtraLight;
    if (fc <= 50)
        return QFont::Light;
    if (fc <= 80)
        return QFont::Normal;
    if (fc <= 100)
        return QFont::Medium;
    if (fc <= 180)
        return QFont::DemiBold;
    if (fc <= 200)
        return QFont::Bold;
    if (fc <= 205)
        return QFont::ExtraBold;
    return QFont::Black;
}

QFont FontStore::font(const Face &f, qreal px) const
{
    QString family = f.family;
    if (!f.enabled && !f.file.isEmpty()) {
        if (!m_loaded.contains(f.file)) {
            const int id = QFontDatabase::addApplicationFont(f.file);
            m_loaded.insert(f.file, QFontDatabase::applicationFontFamilies(id).value(0));
        }
        if (!m_loaded.value(f.file).isEmpty())
            family = m_loaded.value(f.file);
    }
    QFont q;
    if (QFontDatabase::styles(family).contains(f.style)) {
        q = QFontDatabase::font(family, f.style, 12);
    } else {
        q = QFont(family);
        q.setWeight(qtWeight(f.weight));
        q.setItalic(f.slant > 0);
    }
    q.setFamilies({family});
    q.setPixelSize(qMax(1, qRound(px)));
    q.setStyleStrategy(QFont::NoFontMerging);
    return q;
}

QHash<int, QString> FontStore::names(const Face &f) const
{
    QHash<int, QString> out;
    const QRawFont raw = QRawFont::fromFont(font(f, 12));
    const QByteArray t = raw.fontTable("name");
    if (t.size() < 6)
        return out;
    auto u16 = [&](int o) -> int { return o + 1 < t.size() ? (int(uchar(t[o])) << 8) | uchar(t[o + 1]) : 0; };
    const int count = u16(2), strOff = u16(4);
    QHash<int, int> score;
    for (int i = 0; i < count; ++i) {
        const int r = 6 + i * 12;
        if (r + 12 > t.size())
            break;
        const int pid = u16(r), eid = u16(r + 2), lid = u16(r + 4), nid = u16(r + 6), len = u16(r + 8), off = u16(r + 10);
        const int start = strOff + off;
        if (start + len > t.size())
            continue;
        QString v;
        int s = -1;
        if (pid == 3 || pid == 0) {
            for (int k = 0; k + 1 < len; k += 2)
                v += QChar(ushort(u16(start + k)));
            s = (pid == 3 && lid == 0x409) ? 3 : 2;
        } else if (pid == 1 && eid == 0) {
            v = QString::fromLatin1(t.mid(start, len));
            s = lid == 0 ? 1 : 0;
        }
        if (s < 0)
            continue;
        if (!score.contains(nid) || s > score.value(nid)) {
            score.insert(nid, s);
            out.insert(nid, v.trimmed());
        }
    }
    return out;
}

QList<uint> FontStore::repertoire(const Face &f) const
{
    const QString key = f.file + QLatin1Char('#') + QString::number(f.index) + f.family + f.style;
    auto it = m_repertoire.constFind(key);
    if (it != m_repertoire.constEnd())
        return *it;
    QList<uint> chars;
    const QRawFont raw = QRawFont::fromFont(font(f, 24));
    for (uint c = 0x21; c <= 0xFFFF; ++c) {
        if ((c >= 0x7F && c <= 0xA0) || (c >= 0xD800 && c <= 0xF8FF) || c == 0xFEFF || c == 0xAD)
            continue;
        if (raw.supportsCharacter(c))
            chars << c;
    }
    for (uint c = 0x1F300; c <= 0x1FAFF; ++c)
        if (raw.supportsCharacter(c))
            chars << c;
    m_repertoire.insert(key, chars);
    return chars;
}
