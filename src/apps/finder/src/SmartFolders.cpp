#include "SmartFolders.h"
#include "Alert.h"

#include "FileOps.h"
#include "FilePanel.h"
#include "FileUtil.h"
#include "Models.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

static const char kSuffix[] = ".savedSearch";

QList<QPair<QString, QString>> SmartQuery::kinds()
{
    auto t = [](const char *s) { return QApplication::translate("Finder", s); };
    return {{QString(), t("Any")},
            {QStringLiteral("application"), t("Application")},
            {QStringLiteral("archive"), t("Archive")},
            {QStringLiteral("document"), t("Document")},
            {QStringLiteral("folder"), t("Folder")},
            {QStringLiteral("image"), t("Image")},
            {QStringLiteral("movie"), t("Movie")},
            {QStringLiteral("music"), t("Music")},
            {QStringLiteral("pdf"), t("PDF")},
            {QStringLiteral("presentation"), t("Presentation")},
            {QStringLiteral("spreadsheet"), t("Spreadsheet")},
            {QStringLiteral("text"), t("Text")}};
}

QString SmartQuery::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/Saved Searches");
}

bool SmartQuery::isSmartFolder(const QString &path)
{
    return path.endsWith(QLatin1String(kSuffix), Qt::CaseInsensitive) && QFileInfo(path).isFile();
}

QString SmartQuery::searchRoot() const
{
    return root.isEmpty() || !QFileInfo(root).isDir() ? QDir::homePath() : root;
}

SmartQuery SmartQuery::load(const QString &path)
{
    QSettings f(path, QSettings::IniFormat);
    f.beginGroup(QStringLiteral("SmartFolder"));
    SmartQuery q;
    q.name = f.value(QStringLiteral("Name"), QFileInfo(path).completeBaseName()).toString();
    q.root = f.value(QStringLiteral("Root")).toString();
    q.text = f.value(QStringLiteral("NameContains")).toString();
    q.kind = f.value(QStringLiteral("Kind")).toString();
    q.tag = f.value(QStringLiteral("Tag")).toString();
    q.modifiedDays = f.value(QStringLiteral("ModifiedWithinDays"), 0).toInt();
    return q;
}

bool SmartQuery::save(const QString &path) const
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSettings f(path, QSettings::IniFormat);
    f.clear();
    f.beginGroup(QStringLiteral("SmartFolder"));
    f.setValue(QStringLiteral("Name"), name);
    f.setValue(QStringLiteral("Root"), root);
    f.setValue(QStringLiteral("NameContains"), text);
    f.setValue(QStringLiteral("Kind"), kind);
    f.setValue(QStringLiteral("Tag"), tag);
    f.setValue(QStringLiteral("ModifiedWithinDays"), modifiedDays);
    f.endGroup();
    f.sync();
    return f.status() == QSettings::NoError;
}

QString SmartQuery::saveNew() const
{
    const QString dir = folder();
    QDir().mkpath(dir);
    QString base = name.trimmed();
    base.replace(QLatin1Char('/'), QLatin1Char('-'));
    if (base.isEmpty())
        base = QApplication::translate("Finder", "Untitled Smart Folder");
    const QString path = QDir(dir).filePath(FileUtil::uniqueName(dir, base + QLatin1String(kSuffix), false));
    return save(path) ? path : QString();
}

static bool kindMatches(const QString &kind, const QString &path, const QFileInfo &fi)
{
    if (kind == QLatin1String("folder"))
        return fi.isDir();
    if (fi.isDir())
        return false;
    if (kind == QLatin1String("application"))
        return FileUtil::isDesktopFile(path) || FileUtil::isProgram(fi);
    if (kind == QLatin1String("archive"))
        return FileOps::isArchive(path);
    static const QMimeDatabase db;
    const QMimeType t = db.mimeTypeForFile(fi, QMimeDatabase::MatchExtension);
    const QString n = t.name();
    if (kind == QLatin1String("pdf"))
        return n == QLatin1String("application/pdf");
    if (kind == QLatin1String("image"))
        return n.startsWith(QLatin1String("image/"));
    if (kind == QLatin1String("movie"))
        return n.startsWith(QLatin1String("video/"));
    if (kind == QLatin1String("music"))
        return n.startsWith(QLatin1String("audio/"));
    if (kind == QLatin1String("text"))
        return t.inherits(QStringLiteral("text/plain"));
    const bool presentation = n.contains(QLatin1String("presentation")) || n.contains(QLatin1String("powerpoint")) ||
                              n == QLatin1String("application/vnd.apple.keynote");
    const bool spreadsheet = n.contains(QLatin1String("spreadsheet")) || n.contains(QLatin1String("excel")) ||
                             n == QLatin1String("text/csv") || n == QLatin1String("application/vnd.apple.numbers");
    if (kind == QLatin1String("presentation"))
        return presentation;
    if (kind == QLatin1String("spreadsheet"))
        return spreadsheet;
    if (kind == QLatin1String("document"))
        return presentation || spreadsheet || n == QLatin1String("application/pdf") || n == QLatin1String("application/rtf") ||
               n.contains(QLatin1String("opendocument")) || n.contains(QLatin1String("msword")) ||
               n.contains(QLatin1String("wordprocessing")) || n == QLatin1String("application/epub+zip") ||
               n == QLatin1String("text/markdown") || n == QLatin1String("application/vnd.apple.pages") ||
               (t.inherits(QStringLiteral("text/plain")) && !t.inherits(QStringLiteral("application/x-executable")));
    return true;
}

bool SmartQuery::matches(const QString &path, const QFileInfo &fi) const
{
    if (!text.isEmpty() && !fi.fileName().contains(text, Qt::CaseInsensitive) &&
        !(FileUtil::isDesktopFile(path) && FileUtil::desktopEntry(path).name.contains(text, Qt::CaseInsensitive)))
        return false;
    if (modifiedDays > 0 && fi.lastModified() < QDateTime::currentDateTime().addDays(-modifiedDays))
        return false;
    if (!kind.isEmpty() && !kindMatches(kind, path, fi))
        return false;
    if (!tag.isEmpty() && !FileUtil::tags(path).contains(tag, Qt::CaseInsensitive))
        return false;
    return true;
}

std::function<bool(const QString &, const QFileInfo &)> SmartQuery::matcher() const
{
    const SmartQuery q = *this;
    return [q](const QString &path, const QFileInfo &fi) { return q.matches(path, fi); };
}

SmartFolderDialog::SmartFolderDialog(const SmartQuery &start, const QString &here, QWidget *parent)
    : MacDialog(parent)
    , m_here(here)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowModality(Qt::NonModal);
    setLightsEnabled(true, true, false);
    setWindowTitle(tr("New Smart Folder"));
    auto *v = new QVBoxLayout(body());
    v->setContentsMargins(20, 14, 20, 16);
    auto *f = new QFormLayout;
    f->setLabelAlignment(Qt::AlignRight);

    m_name = new QLineEdit(start.name.isEmpty() ? tr("Untitled Smart Folder") : start.name, this);
    f->addRow(tr("Save As:"), m_name);

    m_where = new QComboBox(this);
    m_where->addItem(tr("This Mac"), QString());
    if (!here.isEmpty() && here != QDir::homePath())
        m_where->addItem(QStringLiteral("“%1”").arg(FileUtil::displayName(QFileInfo(here))), here);
    if (!start.root.isEmpty() && m_where->findData(start.root) < 0)
        m_where->addItem(QStringLiteral("“%1”").arg(FileUtil::displayName(QFileInfo(start.root))), start.root);
    m_where->setCurrentIndex(qMax(0, m_where->findData(start.root)));
    f->addRow(tr("Search:"), m_where);

    m_text = new QLineEdit(start.text, this);
    m_text->setPlaceholderText(tr("Any name"));
    f->addRow(tr("Name contains:"), m_text);

    m_kind = new QComboBox(this);
    for (const auto &k : SmartQuery::kinds())
        m_kind->addItem(k.second, k.first);
    m_kind->setCurrentIndex(qMax(0, m_kind->findData(start.kind)));
    f->addRow(tr("Kind:"), m_kind);

    m_tag = new QComboBox(this);
    m_tag->addItem(tr("Any"), QString());
    for (const FileUtil::TagDef &t : FileUtil::tagDefs())
        m_tag->addItem(QApplication::translate("Finder", t.name.toUtf8().constData()), t.name);
    if (!start.tag.isEmpty() && m_tag->findData(start.tag) < 0)
        m_tag->addItem(start.tag, start.tag);
    m_tag->setCurrentIndex(qMax(0, m_tag->findData(start.tag)));
    f->addRow(tr("Tag:"), m_tag);

    m_modified = new QComboBox(this);
    const QPair<int, QString> times[] = {{0, tr("Any time")}, {1, tr("Today")}, {7, tr("Within the last week")},
                                         {30, tr("Within the last month")}, {365, tr("Within the last year")}};
    for (const auto &t : times)
        m_modified->addItem(t.second, t.first);
    m_modified->setCurrentIndex(qMax(0, m_modified->findData(start.modifiedDays)));
    f->addRow(tr("Last modified:"), m_modified);
    v->addLayout(f);

    m_count = new QLabel(this);
    m_count->setEnabled(false);
    v->addWidget(m_count);
    m_sidebar = new QCheckBox(tr("Add To Sidebar"), this);
    m_sidebar->setChecked(true);
    v->addWidget(m_sidebar);

    auto *buttons = new QHBoxLayout;
    auto *cancel = new AquaButton(tr("Cancel"), this);
    auto *save = new AquaButton(tr("Save"), this);
    save->setDefault(true);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    v->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &SmartFolderDialog::save);

    m_delay.setSingleShot(true);
    m_delay.setInterval(300);
    connect(&m_delay, &QTimer::timeout, this, &SmartFolderDialog::recount);
    auto changed = [this] { m_delay.start(); };
    connect(m_text, &QLineEdit::textChanged, this, changed);
    for (QComboBox *c : {m_where, m_kind, m_tag, m_modified})
        connect(c, QOverload<int>::of(&QComboBox::currentIndexChanged), this, changed);
    recount();
    resize(380, sizeHint().height());
    m_name->selectAll();
    m_name->setFocus();
}

SmartFolderDialog::~SmartFolderDialog()
{
    if (m_job)
        m_job->cancel();
}

SmartQuery SmartFolderDialog::query() const
{
    SmartQuery q;
    q.name = m_name->text().trimmed();
    q.root = m_where->currentData().toString();
    q.text = m_text->text().trimmed();
    q.kind = m_kind->currentData().toString();
    q.tag = m_tag->currentData().toString();
    q.modifiedDays = m_modified->currentData().toInt();
    return q;
}

void SmartFolderDialog::recount()
{
    if (m_job) {
        m_job->cancel();
        m_job = nullptr;
    }
    const SmartQuery q = query();
    if (q.isEmpty()) {
        m_count->setText(tr("Choose what the folder should collect."));
        return;
    }
    m_found = 0;
    m_count->setText(tr("Searching…"));
    auto *job = new SearchJob(q.searchRoot(), q.matcher(), false);
    connect(job, &QThread::finished, job, &QObject::deleteLater);
    m_job = job;
    connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
        if (job != m_job)
            return;
        m_found += paths.size();
        m_count->setText(m_found == 1 ? tr("1 item so far…") : tr("%1 items so far…").arg(m_found));
    });
    connect(job, &QThread::finished, this, [this, job] {
        if (job == m_job) {
            m_count->setText(m_found >= 4000 ? tr("More than 4,000 items")
                             : m_found == 1  ? tr("1 item")
                                             : tr("%1 items").arg(m_found));
            m_job = nullptr;
        }
    });
    job->start();
}

void SmartFolderDialog::save()
{
    SmartQuery q = query();
    if (q.isEmpty()) {
        Alerts::warning(this, tr("Pick at least one thing for the Smart Folder to look for."));
        return;
    }
    if (q.name.isEmpty())
        q.name = tr("Untitled Smart Folder");
    const QString path = m_file.isEmpty() ? q.saveNew() : (q.save(m_file) ? m_file : QString());
    if (path.isEmpty()) {
        Alerts::warning(this, tr("The Smart Folder couldn’t be saved in “%1”.").arg(SmartQuery::folder()));
        return;
    }
    emit saved(path, m_sidebar->isChecked());
    accept();
}
