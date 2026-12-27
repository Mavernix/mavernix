#include "installer-window.hpp"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStyle>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QVBoxLayout>

namespace {

QString formatBytes(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("Unknown");
    const double gb = bytes / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0)
        return QString::number(gb, 'f', 1) + QStringLiteral(" GB");
    const double mb = bytes / (1024.0 * 1024.0);
    return QString::number(mb, 'f', 1) + QStringLiteral(" MB");
}

PackageMeta inspectPackage(const QString& path)
{
    PackageMeta m;
    m.path = path;
    const QFileInfo fi(path);
    const QString lower = fi.fileName().toLower();
    m.isDeb = lower.endsWith(QLatin1String(".deb"));
    m.isTarZst = lower.endsWith(QLatin1String(".tar.zst"));
    m.name = fi.completeBaseName();
    m.size = formatBytes(fi.size());

    if (m.isTarZst && !QStandardPaths::findExecutable(QStringLiteral("pacman")).isEmpty())
    {
        QProcess p;
        p.start(QStringLiteral("pacman"), {QStringLiteral("-Qpi"), path});
        if (p.waitForFinished(4000) && p.exitCode() == 0)
        {
            for (const QString& line : QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n')))
            {
                const int colon = line.indexOf(QLatin1Char(':'));
                if (colon <= 0)
                    continue;
                const QString k = line.left(colon).trimmed();
                const QString v = line.mid(colon + 1).trimmed();
                if (k == QLatin1String("Name"))
                    m.name = v;
                else if (k == QLatin1String("Version"))
                    m.version = v;
                else if (k == QLatin1String("Architecture"))
                    m.arch = v;
                else if (k == QLatin1String("Installed Size"))
                    m.size = v;
                else if (k == QLatin1String("Description"))
                    m.description = v;
            }
        }
    }
    else if (m.isDeb)
    {
        QString control;
        if (!QStandardPaths::findExecutable(QStringLiteral("dpkg-deb")).isEmpty())
        {
            QProcess p;
            p.start(QStringLiteral("dpkg-deb"), {QStringLiteral("-f"), path});
            if (p.waitForFinished(4000) && p.exitCode() == 0)
                control = QString::fromUtf8(p.readAllStandardOutput());
        }
        else if (!QStandardPaths::findExecutable(QStringLiteral("bsdtar")).isEmpty())
        {
            QProcess p;
            p.start(QStringLiteral("sh"),
                    {QStringLiteral("-c"), QStringLiteral("bsdtar -xOf \"$1\" 'control.tar*' 2>/dev/null | bsdtar -xOf - ./control 2>/dev/null"),
                     QStringLiteral("_"), path});
            if (p.waitForFinished(4000) && p.exitCode() == 0)
                control = QString::fromUtf8(p.readAllStandardOutput());
        }
        for (const QString& line : control.split(QLatin1Char('\n')))
        {
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon <= 0)
                continue;
            const QString k = line.left(colon).trimmed();
            const QString v = line.mid(colon + 1).trimmed();
            if (k == QLatin1String("Package"))
                m.name = v;
            else if (k == QLatin1String("Version"))
                m.version = v;
            else if (k == QLatin1String("Architecture"))
                m.arch = v;
            else if (k == QLatin1String("Description"))
                m.description = v;
            else if (k == QLatin1String("Installed-Size"))
                m.size = v + QStringLiteral(" KB");
        }
    }
    return m;
}

} // namespace

InstallerWindow::InstallerWindow(const QString& packagePath, QWidget* parent)
    : QMainWindow(parent)
{
    setFixedSize(620, 440);
    setWindowIcon(QIcon::fromTheme(QStringLiteral("com.apple.installer"),
                                   QIcon::fromTheme(QStringLiteral("system-software-install"),
                                                    QIcon::fromTheme(QStringLiteral("package-x-generic")))));

    auto* central = new QWidget(this);
    setCentralWidget(central);

    // --- Left rail (macOS Installer step list + package graphic) ---
    auto* left_col = new QVBoxLayout;
    left_col->setContentsMargins(0, 8, 8, 0);
    left_col->setSpacing(10);

    const QStringList stepNames = {
        QStringLiteral("Introduction"),
        QStringLiteral("Destination Select"),
        QStringLiteral("Installation Type"),
        QStringLiteral("Installation"),
        QStringLiteral("Summary"),
    };
    for (const QString& s : stepNames)
    {
        auto* lbl = new QLabel(QStringLiteral("●  ") + s);
        lbl->setWordWrap(true);
        step_labels.append(lbl);
        left_col->addWidget(lbl);
    }
    left_col->addStretch();

    pkg_icon = new QLabel;
    pkg_icon->setFixedSize(112, 112);
    pkg_icon->setAlignment(Qt::AlignCenter);
    const QIcon icon = QIcon::fromTheme(QStringLiteral("com.apple.installer"),
                                        QIcon::fromTheme(QStringLiteral("package-x-generic"),
                                                         QIcon::fromTheme(QStringLiteral("system-software-install"))));
    pkg_icon->setPixmap(icon.pixmap(96, 96));
    left_col->addWidget(pkg_icon, 0, Qt::AlignHCenter);

    // --- Right content card ---
    heading_label = new QLabel;
    QFont hf = heading_label->font();
    hf.setBold(true);
    hf.setPointSize(hf.pointSize() + 4);
    heading_label->setFont(hf);

    auto* card = new QFrame;
    card->setFrameShape(QFrame::StyledPanel);
    card->setAutoFillBackground(true);
    QPalette cardPal = card->palette();
    cardPal.setColor(QPalette::Window, cardPal.color(QPalette::Base));
    card->setPalette(cardPal);

    pages = new QStackedWidget;

    // Page 0: Introduction
    auto* p0 = new QWidget;
    auto* l0 = new QVBoxLayout(p0);
    l0->setContentsMargins(16, 16, 16, 16);
    l0->setSpacing(10);
    intro_title = new QLabel;
    intro_title->setWordWrap(true);
    QFont tf = intro_title->font();
    tf.setBold(true);
    intro_title->setFont(tf);
    intro_body = new QLabel;
    intro_body->setWordWrap(true);
    choose_btn = new QPushButton(QStringLiteral("Choose Package…"));
    choose_btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(choose_btn, &QPushButton::clicked, this, [this]() {
        const QString f = QFileDialog::getOpenFileName(
            this, QStringLiteral("Open Package"), QDir::homePath(),
            QStringLiteral("Packages (*.pkg.tar.zst *.tar.zst *.deb);;All Files (*)"));
        if (!f.isEmpty())
            loadPackage(f);
    });
    l0->addWidget(intro_title);
    l0->addWidget(intro_body);
    l0->addWidget(choose_btn);
    l0->addStretch();
    pages->addWidget(p0);

    // Page 1: Destination Select
    auto* p1 = new QWidget;
    auto* l1 = new QVBoxLayout(p1);
    l1->setContentsMargins(16, 16, 16, 16);
    l1->setSpacing(10);
    l1->addWidget(new QLabel(QStringLiteral("Select a destination for this software:")));
    auto* diskBox = new QFrame;
    diskBox->setFrameShape(QFrame::StyledPanel);
    auto* diskRow = new QHBoxLayout(diskBox);
    auto* diskIcon = new QLabel;
    diskIcon->setPixmap(QIcon::fromTheme(QStringLiteral("drive-harddisk")).pixmap(40, 40));
    dest_disk = new QLabel;
    dest_free = new QLabel;
    auto* diskInfo = new QVBoxLayout;
    diskInfo->addWidget(dest_disk);
    diskInfo->addWidget(dest_free);
    diskRow->addWidget(diskIcon);
    diskRow->addLayout(diskInfo, 1);
    l1->addWidget(diskBox);
    l1->addStretch();
    pages->addWidget(p1);

    // Page 2: Installation Type
    auto* p2 = new QWidget;
    auto* l2 = new QVBoxLayout(p2);
    l2->setContentsMargins(16, 16, 16, 16);
    l2->setSpacing(10);
    type_summary = new QLabel;
    type_summary->setWordWrap(true);
    l2->addWidget(type_summary);
    l2->addStretch();
    pages->addWidget(p2);

    // Page 3: Installation
    auto* p3 = new QWidget;
    auto* l3 = new QVBoxLayout(p3);
    l3->setContentsMargins(16, 16, 16, 16);
    l3->setSpacing(10);
    progress_status = new QLabel(QStringLiteral("Preparing installation…"));
    progress_bar = new QProgressBar;
    progress_bar->setRange(0, 0);
    install_log = new QTextEdit;
    install_log->setReadOnly(true);
    l3->addWidget(progress_status);
    l3->addWidget(progress_bar);
    l3->addWidget(install_log, 1);
    pages->addWidget(p3);

    // Page 4: Summary
    auto* p4 = new QWidget;
    auto* l4 = new QVBoxLayout(p4);
    l4->setContentsMargins(16, 16, 16, 16);
    l4->setSpacing(10);
    summary_icon = new QLabel;
    summary_title = new QLabel;
    summary_title->setWordWrap(true);
    summary_title->setFont(tf);
    summary_detail = new QLabel;
    summary_detail->setWordWrap(true);
    auto* sumRow = new QHBoxLayout;
    sumRow->addWidget(summary_icon, 0, Qt::AlignTop);
    auto* sumText = new QVBoxLayout;
    sumText->addWidget(summary_title);
    sumText->addWidget(summary_detail);
    sumRow->addLayout(sumText, 1);
    l4->addLayout(sumRow);
    l4->addStretch();
    pages->addWidget(p4);

    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->addWidget(pages);

    auto* right_col = new QVBoxLayout;
    right_col->setSpacing(10);
    right_col->addWidget(heading_label);
    right_col->addWidget(card, 1);

    auto* top_row = new QHBoxLayout;
    top_row->setSpacing(16);
    top_row->addLayout(left_col, 0);
    top_row->addLayout(right_col, 1);

    // --- Bottom buttons ---
    back_btn = new QPushButton(QStringLiteral("Go Back"));
    next_btn = new QPushButton(QStringLiteral("Continue"));
    next_btn->setDefault(true);

    connect(back_btn, &QPushButton::clicked, this, [this]() {
        if (current_step > Intro && current_step < Installing)
            goToStep(current_step - 1);
    });
    connect(next_btn, &QPushButton::clicked, this, [this]() {
        if (current_step == Intro || current_step == Destination)
            goToStep(current_step + 1);
        else if (current_step == InstallType)
            startInstall();
        else if (current_step == Summary)
            close();
    });

    auto* bottom_row = new QHBoxLayout;
    bottom_row->addStretch();
    bottom_row->addWidget(back_btn);
    bottom_row->addWidget(next_btn);

    auto* main_layout = new QVBoxLayout(central);
    main_layout->setContentsMargins(20, 16, 20, 16);
    main_layout->setSpacing(14);
    main_layout->addLayout(top_row, 1);
    main_layout->addLayout(bottom_row);

    if (!packagePath.isEmpty() && QFileInfo::exists(packagePath))
        loadPackage(packagePath);
    else
        loadPackage(QString());
}

InstallerWindow::~InstallerWindow()
{
    if (active_proc && active_proc->state() != QProcess::NotRunning)
    {
        active_proc->kill();
        active_proc->waitForFinished(1000);
    }
    delete temp_dir;
}

void InstallerWindow::loadPackage(const QString& path)
{
    if (path.isEmpty())
    {
        pkg = PackageMeta{};
        setWindowTitle(QStringLiteral("Installer"));
        intro_title->setText(QStringLiteral("No package selected."));
        intro_body->setText(QStringLiteral("Choose a .pkg.tar.zst or .deb package file to install."));
        choose_btn->show();
        goToStep(Intro);
        next_btn->setEnabled(false);
        return;
    }

    pkg = inspectPackage(path);
    setWindowTitle(QStringLiteral("Install %1").arg(pkg.name));
    choose_btn->hide();

    intro_title->setText(QStringLiteral("Welcome to the %1 Installer").arg(pkg.name));
    QString details;
    if (!pkg.version.isEmpty())
        details += QStringLiteral("Version: %1\n").arg(pkg.version);
    if (!pkg.arch.isEmpty())
        details += QStringLiteral("Architecture: %1\n").arg(pkg.arch);
    if (!pkg.description.isEmpty())
        details += QStringLiteral("\n%1\n").arg(pkg.description);
    details += QStringLiteral("\nYou will be guided through the steps necessary to install this software.");
    intro_body->setText(details);

    const QStorageInfo root = QStorageInfo::root();
    dest_disk->setText(QStringLiteral("<b>Macintosh HD</b> (/)"));
    dest_free->setText(QStringLiteral("%1 available").arg(formatBytes(root.bytesAvailable())));

    const bool hasPacman = !QStandardPaths::findExecutable(QStringLiteral("pacman")).isEmpty();
    const bool hasDpkg = !QStandardPaths::findExecutable(QStringLiteral("dpkg")).isEmpty();
    QString method;
    if (pkg.isDeb)
        method = hasDpkg ? QStringLiteral("Native Debian package (apt / dpkg)")
                         : QStringLiteral("Convert via debtap and install with pacman");
    else
        method = hasPacman ? QStringLiteral("Native Arch package (pacman)") : QStringLiteral("Archive");

    type_summary->setText(
        QStringLiteral("This will perform a standard installation of <b>%1</b>.\n\n"
                       "Size: %2\nMethod: %3\n\nClick Install to begin.")
            .arg(pkg.name, pkg.size, method));

    goToStep(Intro);
    next_btn->setEnabled(pkg.isDeb || pkg.isTarZst);
}

void InstallerWindow::goToStep(int step)
{
    current_step = step;
    pages->setCurrentIndex(step);
    updateSidebar();

    static const char* kHeadings[] = {
        "Introduction",
        "Select a Destination",
        "Standard Install",
        "Installing",
        "Summary",
    };
    heading_label->setText(QString::fromLatin1(kHeadings[step]));

    back_btn->setVisible(step != Summary);
    back_btn->setEnabled(step > Intro && step < Installing);
    next_btn->setEnabled(step != Installing);

    if (step == InstallType)
        next_btn->setText(QStringLiteral("Install"));
    else if (step == Summary)
        next_btn->setText(QStringLiteral("Close"));
    else
        next_btn->setText(QStringLiteral("Continue"));
}

void InstallerWindow::updateSidebar()
{
    for (int i = 0; i < step_labels.size(); ++i)
    {
        QLabel* lbl = step_labels[i];
        QString text = lbl->text().mid(3);
        const QString prefix = (i < current_step) ? QStringLiteral("✓  ")
                             : (i == current_step) ? QStringLiteral("●  ")
                                                   : QStringLiteral("○  ");
        lbl->setText(prefix + text);
        QFont f = lbl->font();
        f.setBold(i == current_step);
        lbl->setFont(f);
        lbl->setEnabled(i <= current_step);
    }
}

void InstallerWindow::startInstall()
{
    goToStep(Installing);
    install_log->clear();

    if (pkg.isDeb)
    {
        if (!QStandardPaths::findExecutable(QStringLiteral("apt-get")).isEmpty())
        {
            progress_status->setText(QStringLiteral("Installing Debian package…"));
            active_proc = new QProcess(this);
            active_proc->setProcessChannelMode(QProcess::MergedChannels);
            connect(active_proc, &QProcess::readyReadStandardOutput, this, [this]() {
                install_log->append(QString::fromUtf8(active_proc->readAllStandardOutput()).trimmed());
            });
            connect(active_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                    [this](int code, QProcess::ExitStatus) {
                active_proc->deleteLater();
                active_proc = nullptr;
                finishInstall(code == 0, code == 0 ? QStringLiteral("The installation was completed successfully.")
                                                   : QStringLiteral("The installer encountered an error (exit %1).").arg(code));
            });
            active_proc->start(QStringLiteral("pkexec"), {QStringLiteral("apt-get"), QStringLiteral("install"), QStringLiteral("-y"), pkg.path});
            return;
        }

        if (QStandardPaths::findExecutable(QStringLiteral("debtap")).isEmpty())
        {
            finishInstall(false, QStringLiteral("debtap is not installed. Install debtap to convert .deb packages on Arch Linux."));
            return;
        }

        delete temp_dir;
        temp_dir = new QTemporaryDir;
        if (!temp_dir->isValid())
        {
            finishInstall(false, QStringLiteral("Could not create temporary directory."));
            return;
        }

        progress_status->setText(QStringLiteral("Converting .deb package with debtap…"));
        active_proc = new QProcess(this);
        active_proc->setWorkingDirectory(temp_dir->path());
        active_proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(active_proc, &QProcess::readyReadStandardOutput, this, [this]() {
            install_log->append(QString::fromUtf8(active_proc->readAllStandardOutput()).trimmed());
        });
        connect(active_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this](int code, QProcess::ExitStatus) {
            active_proc->deleteLater();
            active_proc = nullptr;
            if (code != 0)
            {
                finishInstall(false, QStringLiteral("debtap conversion failed (exit %1).").arg(code));
                return;
            }
            const QStringList converted = QDir(temp_dir->path()).entryList({QStringLiteral("*.pkg.tar.zst")}, QDir::Files);
            if (converted.isEmpty())
            {
                finishInstall(false, QStringLiteral("debtap did not produce a .pkg.tar.zst package."));
                return;
            }
            runPacmanInstall(temp_dir->filePath(converted.first()));
        });
        active_proc->start(QStringLiteral("debtap"), {QStringLiteral("-Q"), pkg.path});
        return;
    }

    runPacmanInstall(pkg.path);
}

void InstallerWindow::runPacmanInstall(const QString& pkgPath, const QStringList& extraArgs, bool allowConflictPrompt)
{
    progress_status->setText(QStringLiteral("Installing package…"));
    auto outputBuf = std::make_shared<QString>();
    active_proc = new QProcess(this);
    active_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(active_proc, &QProcess::readyReadStandardOutput, this, [this, outputBuf]() {
        const QString chunk = QString::fromUtf8(active_proc->readAllStandardOutput());
        *outputBuf += chunk;
        const QString trimmed = chunk.trimmed();
        if (!trimmed.isEmpty())
            install_log->append(trimmed);
    });
    connect(active_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, pkgPath, extraArgs, allowConflictPrompt, outputBuf](int code, QProcess::ExitStatus) {
        active_proc->deleteLater();
        active_proc = nullptr;
        if (code == 0)
        {
            finishInstall(true, QStringLiteral("The installation was completed successfully."));
            return;
        }

        if (allowConflictPrompt)
        {
            const QStringList lines = outputBuf->split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            QStringList fileConflicts;
            QStringList pkgConflicts;
            for (const QString& raw : lines)
            {
                const QString line = raw.trimmed();
                if (line.endsWith(QLatin1String("exists in filesystem")))
                {
                    const int colon = line.indexOf(QLatin1String(": "));
                    QString path = (colon >= 0) ? line.mid(colon + 2) : line;
                    path.chop(QStringLiteral(" exists in filesystem").size());
                    path = path.trimmed();
                    if (path.startsWith(QLatin1Char('/')))
                        path = path.mid(1);
                    if (!path.isEmpty())
                        fileConflicts.append(path);
                }
                else if (line.contains(QLatin1String("are in conflict"))
                         || line.contains(QLatin1String("is in conflict"))
                         || line.contains(QLatin1String("conflicting dependencies")))
                {
                    pkgConflicts.append(line);
                }
            }

            if (!fileConflicts.isEmpty() || !pkgConflicts.isEmpty())
            {
                QMessageBox ask(this);
                ask.setIcon(QMessageBox::Question);
                ask.setWindowTitle(QStringLiteral("Conflicts Detected"));

                QString msg;
                if (!pkgConflicts.isEmpty())
                {
                    msg += QStringLiteral("Package conflicts were found:\n• ")
                         + pkgConflicts.mid(0, 6).join(QStringLiteral("\n• "));
                    if (pkgConflicts.size() > 6)
                        msg += QStringLiteral("\n…and %1 more.").arg(pkgConflicts.size() - 6);
                    msg += QStringLiteral("\n\n");
                }
                if (!fileConflicts.isEmpty())
                {
                    msg += QStringLiteral("%1 file(s) already exist on the filesystem (e.g. from a manual install):\n• /")
                               .arg(fileConflicts.size())
                         + fileConflicts.mid(0, 8).join(QStringLiteral("\n• /"));
                    if (fileConflicts.size() > 8)
                        msg += QStringLiteral("\n…and %1 more.").arg(fileConflicts.size() - 8);
                }
                ask.setText(QStringLiteral("Installation cannot proceed without resolving conflicts."));
                ask.setInformativeText(msg.trimmed());

                QPushButton* overwriteExactBtn = nullptr;
                QPushButton* overwriteAllBtn = nullptr;
                if (!fileConflicts.isEmpty())
                {
                    overwriteExactBtn = ask.addButton(QStringLiteral("Overwrite Conflicting Files"), QMessageBox::AcceptRole);
                    overwriteAllBtn = ask.addButton(QStringLiteral("Overwrite All (*)"), QMessageBox::ActionRole);
                }
                if (!pkgConflicts.isEmpty() && fileConflicts.isEmpty())
                {
                    ask.addButton(QStringLiteral("Replace Conflicting Packages"), QMessageBox::AcceptRole);
                }
                QPushButton* cancelBtn = ask.addButton(QMessageBox::Cancel);
                ask.setDefaultButton(cancelBtn);
                ask.exec();

                QAbstractButton* clicked = ask.clickedButton();
                if (clicked != nullptr && clicked != cancelBtn)
                {
                    QStringList retryArgs = extraArgs;
                    if (!pkgConflicts.isEmpty() && !retryArgs.contains(QStringLiteral("--ask=4")))
                        retryArgs << QStringLiteral("--ask=4");
                    if (clicked == overwriteAllBtn)
                    {
                        retryArgs << QStringLiteral("--overwrite") << QStringLiteral("*");
                    }
                    else if (clicked == overwriteExactBtn)
                    {
                        for (const QString& p : fileConflicts)
                            retryArgs << QStringLiteral("--overwrite") << p;
                    }
                    install_log->append(QStringLiteral("\n--- Retrying with conflict resolution ---"));
                    runPacmanInstall(pkgPath, retryArgs, false);
                    return;
                }
            }
        }

        finishInstall(false, QStringLiteral("pacman exited with code %1.").arg(code));
    });

    QStringList args{QStringLiteral("pacman"), QStringLiteral("-U"), QStringLiteral("--noconfirm")};
    args << extraArgs << pkgPath;
    active_proc->start(QStringLiteral("pkexec"), args);
}

void InstallerWindow::finishInstall(bool ok, const QString& message)
{
    install_succeeded = ok;
    const QIcon icon = ok ? style()->standardIcon(QStyle::SP_DialogApplyButton)
                          : style()->standardIcon(QStyle::SP_MessageBoxCritical);
    summary_icon->setPixmap(icon.pixmap(48, 48));
    summary_title->setText(ok ? QStringLiteral("The installation was successful.")
                              : QStringLiteral("The installation failed."));
    summary_detail->setText(message);
    goToStep(Summary);
}
