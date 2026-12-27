#include "printers-pane.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

namespace {

struct DiscoveredPrinter
{
    QString name;
    QString uri;
    QString model;
    QString driver;
};

QString sanitizeQueueName(const QString& raw)
{
    QString s = raw.trimmed();
    s.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), QStringLiteral("_"));
    s.remove(QRegularExpression(QStringLiteral("^_+|_+$")));
    return s.isEmpty() ? QStringLiteral("Printer") : s.left(64);
}

QString runCommand(const QString& program, const QStringList& args, int timeoutMs = 4000, int* exitCode = nullptr)
{
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForFinished(timeoutMs))
    {
        proc.kill();
        proc.waitForFinished(500);
        if (exitCode)
            *exitCode = -1;
        return {};
    }
    if (exitCode)
        *exitCode = proc.exitCode();
    return QString::fromUtf8(proc.readAllStandardOutput());
}

QList<DiscoveredPrinter> parseIppfind(const QString& output)
{
    QList<DiscoveredPrinter> out;
    QSet<QString> seen;
    for (const QString& line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        const QStringList parts = line.split(QLatin1Char('\t'));
        if (parts.size() < 2)
            continue;
        const QString name = parts[0].trimmed();
        const QString uri = parts[1].trimmed();
        if (uri.isEmpty() || seen.contains(uri))
            continue;
        seen.insert(uri);
        out.append({name, uri, name, QStringLiteral("everywhere")});
    }
    return out;
}

QList<DiscoveredPrinter> parseDriverless(const QString& output)
{
    QList<DiscoveredPrinter> out;
    const QRegularExpression re(QStringLiteral("^\"([^\"]+)\"\\s+\\S+\\s+\"([^\"]*)\"\\s+\"([^\"]*)\""));
    for (const QString& line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        const QRegularExpressionMatch m = re.match(line.trimmed());
        if (!m.hasMatch())
            continue;
        const QString driverUri = m.captured(1);
        if (driverUri.startsWith(QLatin1String("driverless-fax:")))
            continue;
        QString uri = driverUri;
        if (uri.startsWith(QLatin1String("driverless:")))
            uri = uri.mid(11);
        const QString model = m.captured(3);
        QString name = model;
        const int comma = name.indexOf(QLatin1Char(','));
        if (comma > 0)
            name = name.left(comma).trimmed();
        out.append({name, uri, model, driverUri});
    }
    return out;
}

} // namespace

PrintersPane::PrintersPane(Choices& choices, QWidget* parent) : QWidget(parent)
{
    words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();

    printer_list = new QListWidget;
    printer_list->setIconSize(QSize(32, 32));
    printer_list->setFixedSize(source_list_size.width(), source_list_size.height() - 32);
    connect(printer_list, &QListWidget::currentRowChanged, this, [this](int) { showSelected(); });

    add_button = new QPushButton(QStringLiteral("+"));
    add_button->setFixedWidth(30);
    add_button->setToolTip(word("printers_add", "Add a printer"));
    connect(add_button, &QPushButton::clicked, this, &PrintersPane::addPrinterDialog);

    remove_button = new QPushButton(QStringLiteral("−"));
    remove_button->setFixedWidth(30);
    remove_button->setToolTip(word("printers_remove", "Remove selected printer"));
    connect(remove_button, &QPushButton::clicked, this, &PrintersPane::removeSelected);

    auto* list_buttons = new QHBoxLayout;
    list_buttons->setSpacing(4);
    list_buttons->addWidget(add_button);
    list_buttons->addWidget(remove_button);
    list_buttons->addStretch();

    auto* left_col = new QVBoxLayout;
    left_col->setSpacing(6);
    left_col->addWidget(printer_list);
    left_col->addLayout(list_buttons);

    auto* detail_box = new QFrame;
    detail_box->setFrameShape(QFrame::StyledPanel);
    detail_box->setFixedSize(detail_box_size.width(), source_list_size.height());

    detail_icon = new QLabel;
    detail_icon->setFixedSize(48, 48);

    detail_name = new QLabel;
    QFont name_font = detail_name->font();
    name_font.setBold(true);
    name_font.setPointSize(name_font.pointSize() + 1);
    detail_name->setFont(name_font);

    detail_status = new QLabel;
    detail_status->setFont(scaled_font(detail_status->font(), small_words_scale));

    auto* header_text = new QVBoxLayout;
    header_text->setSpacing(2);
    header_text->addWidget(detail_name);
    header_text->addWidget(detail_status);

    auto* header = new QHBoxLayout;
    header->setSpacing(12);
    header->addWidget(detail_icon);
    header->addLayout(header_text, 1);

    detail_location = new QLabel;
    detail_location->setWordWrap(true);
    detail_uri = new QLabel;
    detail_uri->setWordWrap(true);
    detail_uri->setFont(scaled_font(detail_uri->font(), small_words_scale));

    auto* info_form = new QFormLayout;
    info_form->setContentsMargins(0, 8, 0, 8);
    info_form->setVerticalSpacing(6);
    info_form->addRow(word("printers_location", "Location:"), detail_location);
    info_form->addRow(word("printers_uri", "Address:"), detail_uri);

    queue_button = new QPushButton(word("printers_open_queue", "Open Print Queue…"));
    test_button = new QPushButton(word("printers_test_page", "Print Test Page"));
    pause_button = new QPushButton(word("printers_pause", "Pause"));
    default_button = new QPushButton(word("printers_set_default", "Set as Default"));

    connect(queue_button, &QPushButton::clicked, this, &PrintersPane::openQueueDialog);
    connect(test_button, &QPushButton::clicked, this, &PrintersPane::printTestPage);
    connect(pause_button, &QPushButton::clicked, this, &PrintersPane::togglePause);
    connect(default_button, &QPushButton::clicked, this, [this]() {
        if (auto* item = printer_list->currentItem())
            setDefaultPrinter(item->data(Qt::UserRole).toString());
    });

    auto* btn_row1 = new QHBoxLayout;
    btn_row1->setSpacing(8);
    btn_row1->addWidget(queue_button);
    btn_row1->addWidget(test_button);
    btn_row1->addStretch();

    auto* btn_row2 = new QHBoxLayout;
    btn_row2->setSpacing(8);
    btn_row2->addWidget(pause_button);
    btn_row2->addWidget(default_button);
    btn_row2->addStretch();

    auto* detail_layout = new QVBoxLayout(detail_box);
    detail_layout->setContentsMargins(box_margin_px, box_margin_px, box_margin_px, box_margin_px);
    detail_layout->setSpacing(10);
    detail_layout->addLayout(header);
    detail_layout->addLayout(info_form);
    detail_layout->addLayout(btn_row1);
    detail_layout->addLayout(btn_row2);
    detail_layout->addStretch();

    auto* columns = new QHBoxLayout;
    columns->setSpacing(list_to_box_px);
    columns->addLayout(left_col);
    columns->addWidget(detail_box);

    default_combo = new QComboBox;
    default_combo->setMinimumWidth(220);
    connect(default_combo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (refreshing || index < 0)
            return;
        const QString name = default_combo->itemData(index).toString();
        if (!name.isEmpty())
            setDefaultPrinter(name);
    });

    auto* default_row = new QHBoxLayout;
    default_row->setSpacing(8);
    default_row->addWidget(new QLabel(word("printers_default", "Default printer:")));
    default_row->addWidget(default_combo);
    default_row->addStretch();

    error_label = new QLabel;
    error_label->setWordWrap(true);
    error_label->setStyleSheet(QStringLiteral("color: #c0392b;"));
    error_label->hide();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addLayout(columns);
    layout->addLayout(default_row);
    layout->addWidget(error_label);
    layout->addStretch();

    refreshPrinters();
}

void PrintersPane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshPrinters();
}

QString PrintersPane::word(const char* key, const char* fallback) const
{
    const QString v = words.value(QLatin1String(key)).toString();
    return v.isEmpty() ? QString::fromUtf8(fallback) : v;
}

bool PrintersPane::runCupsAdmin(const QStringList& args, QString* errorOut)
{
    QProcess proc;
    proc.start(QStringLiteral("lpadmin"), args);
    if (!proc.waitForFinished(10000))
    {
        if (errorOut)
            *errorOut = QStringLiteral("lpadmin timed out.");
        return false;
    }
    if (proc.exitCode() == 0)
        return true;

    const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    // Retry via pkexec if the user lacks direct CUPS admin rights.
    if (!QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
    {
        QProcess elevated;
        elevated.start(QStringLiteral("pkexec"), QStringList{QStringLiteral("lpadmin")} + args);
        if (elevated.waitForFinished(30000) && elevated.exitCode() == 0)
            return true;
        if (errorOut)
        {
            const QString e2 = QString::fromUtf8(elevated.readAllStandardError()).trimmed();
            *errorOut = e2.isEmpty() ? err : e2;
        }
        return false;
    }
    if (errorOut)
        *errorOut = err;
    return false;
}

void PrintersPane::refreshPrinters()
{
    refreshing = true;
    const QString selected = printer_list->currentItem()
        ? printer_list->currentItem()->data(Qt::UserRole).toString()
        : QString();

    printers.clear();
    default_name.clear();

    const QString defOut = runCommand(QStringLiteral("lpstat"), {QStringLiteral("-d")});
    for (const QString& line : defOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon > 0 && line.contains(QLatin1String("default"), Qt::CaseInsensitive))
            default_name = line.mid(colon + 1).trimmed();
    }

    const QString vOut = runCommand(QStringLiteral("lpstat"), {QStringLiteral("-v")});
    const QRegularExpression vRe(QStringLiteral("^device for ([^:]+):\\s*(.+)$"));
    for (const QString& line : vOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        const QRegularExpressionMatch m = vRe.match(line.trimmed());
        if (!m.hasMatch())
            continue;
        PrinterInfo info;
        info.name = m.captured(1).trimmed();
        info.uri = m.captured(2).trimmed();
        info.isDefault = (info.name == default_name);
        printers.insert(info.name, info);
    }

    const QString pOut = runCommand(QStringLiteral("lpstat"), {QStringLiteral("-l"), QStringLiteral("-p")});
    QString current;
    const QRegularExpression pRe(QStringLiteral("^printer (\\S+)\\s+(.*)$"));
    for (const QString& line : pOut.split(QLatin1Char('\n')))
    {
        const QRegularExpressionMatch m = pRe.match(line);
        if (m.hasMatch())
        {
            current = m.captured(1);
            PrinterInfo& info = printers[current];
            info.name = current;
            const QString rest = m.captured(2);
            info.paused = rest.contains(QLatin1String("disabled"), Qt::CaseInsensitive);
            if (info.paused)
                info.status = word("printers_paused", "Paused");
            else if (rest.contains(QLatin1String("printing"), Qt::CaseInsensitive))
                info.status = word("printers_printing", "Printing");
            else
                info.status = word("printers_idle", "Idle");
            info.isDefault = (current == default_name);
        }
        else if (!current.isEmpty())
        {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1String("Location:")))
                printers[current].location = trimmed.mid(9).trimmed();
        }
    }

    printer_list->clear();
    default_combo->clear();
    const QIcon icon = QIcon::fromTheme(QStringLiteral("printer"), QIcon::fromTheme(QStringLiteral("preferences-devices-printer")));
    int selectRow = -1;
    int row = 0;
    for (auto it = printers.constBegin(); it != printers.constEnd(); ++it)
    {
        const PrinterInfo& p = it.value();
        QString label = p.name;
        label.replace(QLatin1Char('_'), QLatin1Char(' '));
        auto* item = new QListWidgetItem(icon, p.isDefault ? label + QStringLiteral(" (Default)") : label);
        item->setData(Qt::UserRole, p.name);
        printer_list->addItem(item);
        default_combo->addItem(label, p.name);
        if (p.name == selected || (selected.isEmpty() && p.isDefault))
            selectRow = row;
        ++row;
    }
    if (selectRow < 0 && printer_list->count() > 0)
        selectRow = 0;
    if (selectRow >= 0)
        printer_list->setCurrentRow(selectRow);
    const int defIdx = default_combo->findData(default_name);
    if (defIdx >= 0)
        default_combo->setCurrentIndex(defIdx);
    default_combo->setEnabled(default_combo->count() > 0);
    refreshing = false;
    showSelected();
}

void PrintersPane::showSelected()
{
    const auto* item = printer_list->currentItem();
    const bool has = item && printers.contains(item->data(Qt::UserRole).toString());
    remove_button->setEnabled(has);
    queue_button->setEnabled(has);
    test_button->setEnabled(has);
    pause_button->setEnabled(has);
    default_button->setEnabled(has);

    if (!has)
    {
        detail_icon->clear();
        detail_name->setText(word("printers_none", "No printer selected"));
        detail_status->setText(word("printers_none_hint", "Click + to add a printer."));
        detail_location->setText(QStringLiteral("—"));
        detail_uri->setText(QStringLiteral("—"));
        return;
    }

    const PrinterInfo& p = printers[item->data(Qt::UserRole).toString()];
    const QIcon icon = QIcon::fromTheme(QStringLiteral("printer"), QIcon::fromTheme(QStringLiteral("preferences-devices-printer")));
    detail_icon->setPixmap(icon.pixmap(48, 48));
    QString title = p.name;
    title.replace(QLatin1Char('_'), QLatin1Char(' '));
    detail_name->setText(title);
    detail_status->setText(p.isDefault ? p.status + QStringLiteral(" · Default") : p.status);
    detail_location->setText(p.location.isEmpty() ? QStringLiteral("—") : p.location);
    detail_uri->setText(p.uri.isEmpty() ? QStringLiteral("—") : p.uri);
    pause_button->setText(p.paused ? word("printers_resume", "Resume") : word("printers_pause", "Pause"));
    default_button->setEnabled(!p.isDefault);
}

void PrintersPane::setDefaultPrinter(const QString& name)
{
    error_label->hide();
    QString err;
    if (!runCupsAdmin({QStringLiteral("-d"), name}, &err))
    {
        error_label->setText(err.isEmpty() ? word("printers_err_default", "Could not set default printer.") : err);
        error_label->show();
    }
    refreshPrinters();
}

void PrintersPane::removeSelected()
{
    const auto* item = printer_list->currentItem();
    if (!item)
        return;
    const QString name = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(this, word("printers_remove_title", "Remove Printer"),
                              word("printers_remove_body", "Remove printer “%1”?").arg(name)) != QMessageBox::Yes)
        return;

    error_label->hide();
    QString err;
    if (!runCupsAdmin({QStringLiteral("-x"), name}, &err))
    {
        error_label->setText(err.isEmpty() ? word("printers_err_remove", "Could not remove printer.") : err);
        error_label->show();
    }
    refreshPrinters();
}

void PrintersPane::togglePause()
{
    const auto* item = printer_list->currentItem();
    if (!item)
        return;
    const QString name = item->data(Qt::UserRole).toString();
    const bool paused = printers.value(name).paused;
    const QString cmd = paused ? QStringLiteral("cupsenable") : QStringLiteral("cupsdisable");
    int code = 0;
    runCommand(cmd, {name}, 5000, &code);
    if (code != 0 && !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
        runCommand(QStringLiteral("pkexec"), {cmd, name}, 30000);
    refreshPrinters();
}

void PrintersPane::printTestPage()
{
    const auto* item = printer_list->currentItem();
    if (!item)
        return;
    const QString name = item->data(Qt::UserRole).toString();
    const QString testFile = QStringLiteral("/usr/share/cups/data/testprint");
    QProcess proc;
    if (QFileInfo::exists(testFile))
    {
        proc.start(QStringLiteral("lp"), {QStringLiteral("-d"), name, testFile});
    }
    else
    {
        proc.start(QStringLiteral("lp"), {QStringLiteral("-d"), name, QStringLiteral("-t"), QStringLiteral("Mavernix Test Page")});
        proc.write("Mavernix Printer Test Page\n");
        proc.closeWriteChannel();
    }
    if (!proc.waitForFinished(8000) || proc.exitCode() != 0)
    {
        error_label->setText(QString::fromUtf8(proc.readAllStandardError()).trimmed());
        error_label->show();
    }
    else
    {
        QMessageBox::information(this, word("printers_test_page", "Print Test Page"),
                                 word("printers_test_sent", "Test page sent to “%1”.").arg(name));
    }
}

void PrintersPane::openQueueDialog()
{
    const auto* item = printer_list->currentItem();
    if (!item)
        return;
    const QString name = item->data(Qt::UserRole).toString();

    QDialog dlg(this);
    dlg.setWindowTitle(word("printers_queue_title", "Print Queue — %1").arg(name));
    dlg.resize(480, 300);

    auto* tree = new QTreeWidget;
    tree->setHeaderLabels({word("printers_job", "Job"), word("printers_user", "User"), word("printers_size", "Size")});
    tree->setRootIsDecorated(false);
    tree->header()->setStretchLastSection(true);

    auto loadJobs = [tree, name]() {
        tree->clear();
        const QString out = runCommand(QStringLiteral("lpstat"), {QStringLiteral("-o"), name});
        for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        {
            const QStringList parts = line.simplified().split(QLatin1Char(' '));
            if (parts.size() >= 3)
                new QTreeWidgetItem(tree, {parts[0], parts[1], parts[2] + QStringLiteral(" B")});
        }
    };
    loadJobs();

    auto* cancel_btn = new QPushButton(word("printers_cancel_job", "Cancel Job"));
    auto* refresh_btn = new QPushButton(word("printers_refresh", "Refresh"));
    auto* close_btn = new QPushButton(word("printers_close", "Close"));

    connect(cancel_btn, &QPushButton::clicked, &dlg, [tree, loadJobs]() {
        if (auto* it = tree->currentItem())
        {
            runCommand(QStringLiteral("cancel"), {it->text(0)});
            loadJobs();
        }
    });
    connect(refresh_btn, &QPushButton::clicked, &dlg, loadJobs);
    connect(close_btn, &QPushButton::clicked, &dlg, &QDialog::accept);

    auto* btns = new QHBoxLayout;
    btns->addWidget(cancel_btn);
    btns->addWidget(refresh_btn);
    btns->addStretch();
    btns->addWidget(close_btn);

    auto* l = new QVBoxLayout(&dlg);
    l->addWidget(tree);
    l->addLayout(btns);
    dlg.exec();
}

void PrintersPane::addPrinterDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle(word("printers_add_title", "Add Printer"));
    dlg.resize(520, 400);

    auto* scan_label = new QLabel(word("printers_searching", "Searching for nearby printers…"));
    auto* found_list = new QListWidget;
    found_list->setIconSize(QSize(24, 24));

    auto* name_edit = new QLineEdit;
    auto* uri_edit = new QLineEdit;
    uri_edit->setPlaceholderText(QStringLiteral("ipps://... or ipp://... or socket://..."));
    auto* loc_edit = new QLineEdit;
    auto* driver_edit = new QLineEdit(QStringLiteral("everywhere"));

    auto* form = new QFormLayout;
    form->addRow(word("printers_name", "Name:"), name_edit);
    form->addRow(word("printers_uri", "Address:"), uri_edit);
    form->addRow(word("printers_location", "Location:"), loc_edit);
    form->addRow(word("printers_driver", "Use:"), driver_edit);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(word("printers_add_btn", "Add"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);

    auto updateOk = [buttons, name_edit, uri_edit]() {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!name_edit->text().trimmed().isEmpty() && !uri_edit->text().trimmed().isEmpty());
    };
    connect(name_edit, &QLineEdit::textChanged, &dlg, updateOk);
    connect(uri_edit, &QLineEdit::textChanged, &dlg, updateOk);

    connect(found_list, &QListWidget::currentItemChanged, &dlg, [name_edit, uri_edit, driver_edit](QListWidgetItem* cur) {
        if (!cur)
            return;
        name_edit->setText(sanitizeQueueName(cur->data(Qt::UserRole).toString()));
        uri_edit->setText(cur->data(Qt::UserRole + 1).toString());
        const QString drv = cur->data(Qt::UserRole + 2).toString();
        driver_edit->setText(drv.isEmpty() ? QStringLiteral("everywhere") : drv);
    });

    const bool hasIppfind = !QStandardPaths::findExecutable(QStringLiteral("ippfind")).isEmpty();
    auto* proc = new QProcess(&dlg);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), &dlg,
            [proc, found_list, scan_label, hasIppfind, this](int, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput());
        const QList<DiscoveredPrinter> list = hasIppfind ? parseIppfind(out) : parseDriverless(out);
        const QIcon icon = QIcon::fromTheme(QStringLiteral("printer"));
        for (const DiscoveredPrinter& d : list)
        {
            auto* it = new QListWidgetItem(icon, d.name + QStringLiteral("  —  ") + d.uri);
            it->setData(Qt::UserRole, d.name);
            it->setData(Qt::UserRole + 1, d.uri);
            it->setData(Qt::UserRole + 2, QStringLiteral("everywhere"));
            found_list->addItem(it);
        }
        if (found_list->count() == 0)
            scan_label->setText(word("printers_none_found", "No network printers found automatically. You can enter an address below."));
        else
            scan_label->setText(word("printers_found", "Select a printer below or enter an address:"));
    });
    if (hasIppfind)
        proc->start(QStringLiteral("ippfind"),
                    {QStringLiteral("-T"), QStringLiteral("3"), QStringLiteral("-x"), QStringLiteral("sh"),
                     QStringLiteral("-c"), QStringLiteral("printf \"%s\\t%s\\n\" \"$IPPFIND_SERVICE_NAME\" \"$IPPFIND_SERVICE_URI\""),
                     QStringLiteral(";")});
    else if (!QStandardPaths::findExecutable(QStringLiteral("driverless")).isEmpty())
        proc->start(QStringLiteral("driverless"), {QStringLiteral("list")});
    else
        scan_label->setText(word("printers_manual_hint", "Enter the printer's address (IPP/IPPS/Socket):"));

    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto* layout = new QVBoxLayout(&dlg);
    layout->addWidget(scan_label);
    layout->addWidget(found_list, 1);
    layout->addLayout(form);
    layout->addWidget(buttons);

    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString queue = sanitizeQueueName(name_edit->text());
    const QString uri = uri_edit->text().trimmed();
    const QString drv = driver_edit->text().trimmed().isEmpty() ? QStringLiteral("everywhere") : driver_edit->text().trimmed();
    QStringList args{QStringLiteral("-p"), queue, QStringLiteral("-E"), QStringLiteral("-v"), uri, QStringLiteral("-m"), drv};
    if (!loc_edit->text().trimmed().isEmpty())
        args << QStringLiteral("-L") << loc_edit->text().trimmed();

    error_label->hide();
    QString err;
    if (!runCupsAdmin(args, &err))
    {
        error_label->setText(err.isEmpty() ? word("printers_err_add", "Could not add printer.") : err);
        error_label->show();
    }
    refreshPrinters();
}
