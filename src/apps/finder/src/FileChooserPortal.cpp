#include "FileChooserPortal.h"

#include "FilePanel.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QUrl>
#include <QWindow>

struct PortalFilterRule {
    uint type;
    QString pattern;
};
struct PortalFilterSpec {
    QString name;
    QList<PortalFilterRule> rules;
};
struct PortalChoiceAnswer {
    QString id, value;
};
Q_DECLARE_METATYPE(PortalFilterRule)
Q_DECLARE_METATYPE(PortalFilterSpec)
Q_DECLARE_METATYPE(PortalChoiceAnswer)
Q_DECLARE_METATYPE(QList<PortalChoiceAnswer>)

QDBusArgument &operator<<(QDBusArgument &a, const PortalFilterRule &r)
{
    a.beginStructure();
    a << r.type << r.pattern;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, PortalFilterRule &r)
{
    a.beginStructure();
    a >> r.type >> r.pattern;
    a.endStructure();
    return a;
}
QDBusArgument &operator<<(QDBusArgument &a, const PortalFilterSpec &f)
{
    a.beginStructure();
    a << f.name << f.rules;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, PortalFilterSpec &f)
{
    a.beginStructure();
    a >> f.name >> f.rules;
    a.endStructure();
    return a;
}
QDBusArgument &operator<<(QDBusArgument &a, const PortalChoiceAnswer &c)
{
    a.beginStructure();
    a << c.id << c.value;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, PortalChoiceAnswer &c)
{
    a.beginStructure();
    a >> c.id >> c.value;
    a.endStructure();
    return a;
}

namespace {
const char kService[] = "org.freedesktop.impl.portal.desktop.mavernix";
const char kPath[] = "/org/freedesktop/portal/desktop";

PanelFilter toPanel(const PortalFilterSpec &spec)
{
    PanelFilter f;
    f.name = spec.name;
    for (const PortalFilterRule &r : spec.rules)
        (r.type == 1 ? f.mimes : f.globs) << r.pattern;
    return f;
}

PortalFilterSpec readFilter(const QDBusArgument &arg)
{
    PortalFilterSpec spec;
    arg >> spec;
    return spec;
}

QList<PortalFilterSpec> readFilters(const QVariant &v)
{
    QList<PortalFilterSpec> out;
    if (!v.canConvert<QDBusArgument>())
        return out;
    const QDBusArgument arg = v.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd())
        out << readFilter(arg);
    arg.endArray();
    return out;
}

QVector<PanelChoice> readChoices(const QVariant &v)
{
    QVector<PanelChoice> out;
    if (!v.canConvert<QDBusArgument>())
        return out;
    const QDBusArgument arg = v.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        PanelChoice c;
        arg.beginStructure();
        arg >> c.id >> c.label;
        arg.beginArray();
        while (!arg.atEnd()) {
            QString id, label;
            arg.beginStructure();
            arg >> id >> label;
            arg.endStructure();
            c.options.append({id, label});
        }
        arg.endArray();
        arg >> c.value;
        arg.endStructure();
        out << c;
    }
    arg.endArray();
    return out;
}

QString bytePath(const QVariant &v)
{
    QByteArray b = v.toByteArray();
    while (b.endsWith('\0'))
        b.chop(1);
    return QFile::decodeName(b);
}

bool sameFilter(const PortalFilterSpec &a, const PortalFilterSpec &b)
{
    if (a.name != b.name || a.rules.size() != b.rules.size())
        return false;
    for (int i = 0; i < a.rules.size(); ++i)
        if (a.rules[i].type != b.rules[i].type || a.rules[i].pattern != b.rules[i].pattern)
            return false;
    return true;
}
}

class PortalRequest : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    PortalRequest(FilePanel *panel, QObject *parent)
        : QObject(parent)
        , m_panel(panel)
    {
    }
public slots:
    void Close()
    {
        if (m_panel)
            m_panel->reject();
    }

private:
    QPointer<FilePanel> m_panel;
};

FileChooserPortal::FileChooserPortal(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<QList<PortalFilterRule>>();
    qDBusRegisterMetaType<PortalFilterSpec>();
    qDBusRegisterMetaType<QList<PortalFilterSpec>>();
    qDBusRegisterMetaType<PortalChoiceAnswer>();
    qDBusRegisterMetaType<QList<PortalChoiceAnswer>>();
}

bool FileChooserPortal::registerOnBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    if (!bus.registerObject(QString::fromLatin1(kPath), this,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties))
        return false;
    const auto reply = bus.interface()->registerService(QString::fromLatin1(kService), QDBusConnectionInterface::ReplaceExistingService,
                                                         QDBusConnectionInterface::AllowReplacement);
    return reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered;
}

uint FileChooserPortal::OpenFile(const QDBusObjectPath &handle, const QString &, const QString &parentWindow,
                                 const QString &title, const QVariantMap &options, QVariantMap &)
{
    run(OpenKind, handle, parentWindow, title, options);
    return 2;
}

uint FileChooserPortal::SaveFile(const QDBusObjectPath &handle, const QString &, const QString &parentWindow,
                                 const QString &title, const QVariantMap &options, QVariantMap &)
{
    run(SaveKind, handle, parentWindow, title, options);
    return 2;
}

uint FileChooserPortal::SaveFiles(const QDBusObjectPath &handle, const QString &, const QString &parentWindow,
                                  const QString &title, const QVariantMap &options, QVariantMap &)
{
    run(SaveManyKind, handle, parentWindow, title, options);
    return 2;
}

void FileChooserPortal::run(Kind kind, const QDBusObjectPath &handle, const QString &parentWindow, const QString &title,
                            const QVariantMap &options)
{
    setDelayedReply(true);
    const QDBusMessage call = message();

    auto *panel = new FilePanel(kind == OpenKind ? FilePanel::Open : (kind == SaveKind ? FilePanel::Save : FilePanel::Open));
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setTitle(title);
    panel->setAcceptLabel(options.value(QStringLiteral("accept_label")).toString());

    QList<PortalFilterSpec> filters = readFilters(options.value(QStringLiteral("filters")));
    PortalFilterSpec current;
    bool hasCurrent = false;
    if (options.contains(QStringLiteral("current_filter")) && options.value(QStringLiteral("current_filter")).canConvert<QDBusArgument>()) {
        current = readFilter(options.value(QStringLiteral("current_filter")).value<QDBusArgument>());
        hasCurrent = true;
    }
    int currentIndex = 0;
    if (hasCurrent) {
        currentIndex = -1;
        for (int i = 0; i < filters.size(); ++i)
            if (sameFilter(filters[i], current))
                currentIndex = i;
        if (currentIndex < 0) {
            filters.prepend(current);
            currentIndex = 0;
        }
    }
    QVector<PanelFilter> panelFilters;
    for (const PortalFilterSpec &f : filters)
        panelFilters << toPanel(f);
    panel->setFilters(panelFilters, currentIndex);
    panel->setChoices(readChoices(options.value(QStringLiteral("choices"))));

    if (kind == OpenKind) {
        panel->setMultiple(options.value(QStringLiteral("multiple")).toBool());
        panel->setDirectoryMode(options.value(QStringLiteral("directory")).toBool());
        const QString folder = bytePath(options.value(QStringLiteral("current_folder")));
        if (!folder.isEmpty())
            panel->setFolder(folder);
    } else if (kind == SaveKind) {
        const QString folder = bytePath(options.value(QStringLiteral("current_folder")));
        const QString file = bytePath(options.value(QStringLiteral("current_file")));
        if (!file.isEmpty() && QFileInfo(file).isAbsolute()) {
            panel->selectFile(file);
        } else {
            if (!folder.isEmpty())
                panel->setFolder(folder);
            panel->setFileName(options.value(QStringLiteral("current_name")).toString());
        }
    } else {
        panel->setDirectoryMode(true);
        if (options.value(QStringLiteral("accept_label")).toString().isEmpty())
            panel->setAcceptLabel(QObject::tr("Save"));
        const QString folder = bytePath(options.value(QStringLiteral("current_folder")));
        if (!folder.isEmpty())
            panel->setFolder(folder);
    }

    if (parentWindow.startsWith(QLatin1String("x11:"))) {
        bool ok = false;
        const WId id = parentWindow.mid(4).toULongLong(&ok, 16);
        if (ok && id) {
            panel->winId();
            if (QWindow *foreign = QWindow::fromWinId(id)) {
                panel->windowHandle()->setTransientParent(foreign);
                connect(panel, &QObject::destroyed, foreign, &QObject::deleteLater);
            }
        }
    }
    const bool modal = options.value(QStringLiteral("modal"), true).toBool();
    panel->setWindowModality(modal ? Qt::ApplicationModal : Qt::NonModal);

    auto *request = new PortalRequest(panel, panel);
    QDBusConnection::sessionBus().registerObject(handle.path(), request, QDBusConnection::ExportAllSlots);
    const QString handlePath = handle.path();

    QStringList names;
    if (kind == SaveManyKind && options.value(QStringLiteral("files")).canConvert<QDBusArgument>()) {
        const QDBusArgument arg = options.value(QStringLiteral("files")).value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            QByteArray b;
            arg >> b;
            names << bytePath(b);
        }
        arg.endArray();
    }

    const QList<PortalFilterSpec> sent = filters;
    connect(panel, &QDialog::finished, this, [panel, call, kind, sent, handlePath, names](int result) {
        QDBusConnection::sessionBus().unregisterObject(handlePath);
        QVariantMap results;
        uint response = 1;
        if (result == QDialog::Accepted && !panel->selectedPaths().isEmpty()) {
            response = 0;
            QStringList uris;
            QStringList paths = panel->selectedPaths();
            if (kind == SaveManyKind) {
                const QDir dir(paths.first());
                paths.clear();
                for (const QString &n : names)
                    paths << dir.filePath(QFileInfo(n).fileName());
            }
            for (const QString &p : paths)
                uris << QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded);
            results.insert(QStringLiteral("uris"), uris);
            results.insert(QStringLiteral("writable"), true);
            const int f = panel->currentFilter();
            if (f >= 0 && f < sent.size())
                results.insert(QStringLiteral("current_filter"), QVariant::fromValue(sent[f]));
            QList<PortalChoiceAnswer> answers;
            for (const PanelChoice &c : panel->choices())
                answers.append({c.id, c.value});
            if (!answers.isEmpty())
                results.insert(QStringLiteral("choices"), QVariant::fromValue(answers));
        }
        QDBusConnection::sessionBus().send(call.createReply({QVariant::fromValue(response), results}));
    });
    panel->show();
    panel->raise();
    panel->activateWindow();
}

#include "FileChooserPortal.moc"
