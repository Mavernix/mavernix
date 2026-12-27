#include "users-pane.hpp"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

#include <pwd.h>
#include <unistd.h>

#include "choices.hpp"
#include "pane-parts.hpp"
#include "startup-pane.hpp"

namespace {

QString activeThemeUserPicturesDir(const Choices& choices)
{
    const QString themeName = choices.runningDesktop();
    if (!themeName.isEmpty())
    {
        const QString d = QStandardPaths::locate(
            QStandardPaths::GenericDataLocation, QStringLiteral("mavernix/themes/%1/user-pictures").arg(themeName),
            QStandardPaths::LocateDirectory);
        if (!d.isEmpty())
            return d;
    }
    for (const QString& root : QStandardPaths::locateAll(
             QStandardPaths::GenericDataLocation, QStringLiteral("mavernix/themes"), QStandardPaths::LocateDirectory))
    {
        const QDir dir(root);
        for (const QString& entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        {
            const QString pics = dir.filePath(entry + QStringLiteral("/user-pictures"));
            if (QDir(pics).exists())
                return pics;
        }
    }
    return {};
}

} // namespace

UsersPane::UsersPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    const struct passwd* pw = getpwuid(getuid());
    current_user = pw ? QString::fromLocal8Bit(pw->pw_name) : qEnvironmentVariable("USER");
    current_full_name = pw ? QString::fromLocal8Bit(pw->pw_gecos).section(QLatin1Char(','), 0, 0).trimmed() : QString();
    if (current_full_name.isEmpty())
        current_full_name = current_user;

    QProcess grp;
    grp.start(QStringLiteral("id"), {QStringLiteral("-nG")});
    grp.waitForFinished(2000);
    const QStringList groups = QString::fromUtf8(grp.readAllStandardOutput())
                                   .split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    current_is_admin = groups.contains(QStringLiteral("wheel")) || groups.contains(QStringLiteral("sudo"));

    // Left source list: Current User + Other Users
    user_list = new QListWidget;
    user_list->setIconSize(QSize(32, 32));
    user_list->setFixedSize(source_list_size);

    auto* curHeader = new QListWidgetItem(QStringLiteral("Current User"));
    curHeader->setFlags(Qt::NoItemFlags);
    user_list->addItem(curHeader);

    auto* curItem = new QListWidgetItem(current_full_name + (current_is_admin ? QStringLiteral("\nAdmin") : QStringLiteral("\nStandard")));
    curItem->setData(Qt::UserRole, current_user);
    user_list->addItem(curItem);

    // List other human accounts (UID >= 1000) from /etc/passwd
    QList<QPair<QString, QString>> others;
    setpwent();
    while (const struct passwd* e = getpwent())
    {
        if (e->pw_uid >= 1000 && e->pw_uid < 65000)
        {
            const QString uname = QString::fromLocal8Bit(e->pw_name);
            if (uname != current_user)
            {
                QString fn = QString::fromLocal8Bit(e->pw_gecos).section(QLatin1Char(','), 0, 0).trimmed();
                others.append({uname, fn.isEmpty() ? uname : fn});
            }
        }
    }
    endpwent();
    if (!others.isEmpty())
    {
        auto* otherHeader = new QListWidgetItem(QStringLiteral("Other Users"));
        otherHeader->setFlags(Qt::NoItemFlags);
        user_list->addItem(otherHeader);
        for (const auto& o : others)
        {
            auto* it = new QListWidgetItem(QIcon::fromTheme(QStringLiteral("avatar-default"), QIcon::fromTheme(QStringLiteral("user-identity"))),
                                           o.second + QStringLiteral("\nStandard"));
            it->setData(Qt::UserRole, o.first);
            user_list->addItem(it);
        }
    }
    user_list->setCurrentItem(curItem);

    // Right tabbed box: Password | Login Items
    auto* tabs = new QTabWidget;
    tabs->setFixedSize(detail_box_size);

    auto* pwTab = new QWidget;
    avatar_button = new QPushButton;
    avatar_button->setFixedSize(76, 76);
    avatar_button->setIconSize(QSize(68, 68));
    avatar_button->setToolTip(QStringLiteral("Click to change picture"));
    connect(avatar_button, &QPushButton::clicked, this, &UsersPane::openPicturePicker);

    auto* pw_btn = new QPushButton(QStringLiteral("Change Password…"));
    pw_btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(pw_btn, &QPushButton::clicked, this, []() {
        const QString term = QStandardPaths::findExecutable(QStringLiteral("mavernix-terminal")).isEmpty()
            ? QStringLiteral("foot")
            : QStringLiteral("mavernix-terminal");
        QProcess::startDetached(term, {QStringLiteral("-e"), QStringLiteral("passwd")});
    });

    auto* topRow = new QHBoxLayout;
    topRow->setSpacing(14);
    topRow->addWidget(avatar_button);
    topRow->addWidget(pw_btn, 0, Qt::AlignTop);
    topRow->addStretch();

    full_name_label = new QLabel(current_full_name);
    role_label = new QLabel(current_is_admin ? QStringLiteral("Administrator") : QStringLiteral("Standard"));

    auto* pwForm = new QFormLayout(pwTab);
    pwForm->setContentsMargins(box_margin_px, box_margin_px, box_margin_px, box_margin_px);
    pwForm->setVerticalSpacing(12);
    pwForm->addRow(QString(), topRow);
    pwForm->addRow(QStringLiteral("Full Name:"), full_name_label);
    pwForm->addRow(QStringLiteral("Account:"), new QLabel(current_user));
    pwForm->addRow(QStringLiteral("Role:"), role_label);
    tabs->addTab(pwTab, QStringLiteral("Password"));

    // Embedded Login Items tab
    auto* loginTab = new QWidget;
    auto* loginLayout = new QVBoxLayout(loginTab);
    loginLayout->setContentsMargins(10, 10, 10, 10);
    loginLayout->addWidget(new StartupPane(choices, loginTab));
    tabs->addTab(loginTab, QStringLiteral("Login Items"));

    auto* rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(list_to_box_px);
    rootLayout->addWidget(user_list);
    rootLayout->addWidget(tabs);

    refreshAvatar();
}

void UsersPane::refreshAvatar()
{
    QIcon icon;
    const QString face = QDir::homePath() + QStringLiteral("/.face");
    if (QFileInfo::exists(face))
        icon = QIcon(face);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("avatar-default"), QIcon::fromTheme(QStringLiteral("user-identity")));
    avatar_button->setIcon(icon);
    if (user_list->count() > 1)
        user_list->item(1)->setIcon(icon);
}

void UsersPane::openPicturePicker()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Choose User Picture"));
    dlg.resize(500, 360);

    auto* cats = new QListWidget;
    cats->setFixedWidth(130);
    auto* grid = new QListWidget;
    grid->setViewMode(QListView::IconMode);
    grid->setIconSize(QSize(64, 64));
    grid->setGridSize(QSize(78, 78));
    grid->setResizeMode(QListView::Adjust);
    grid->setMovement(QListView::Static);

    const QString picsDir = activeThemeUserPicturesDir(choices);
    QStringList categories;
    if (!picsDir.isEmpty())
    {
        for (const QFileInfo& fi : QDir(picsDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            categories << fi.fileName();
    }
    cats->addItem(QStringLiteral("Defaults"));
    cats->addItems(categories);

    auto loadCategory = [grid, picsDir](const QString& cat) {
        grid->clear();
        if (picsDir.isEmpty())
            return;
        const QStringList dirs = (cat == QLatin1String("Defaults"))
            ? QDir(picsDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)
            : QStringList{cat};
        for (const QString& d : dirs)
        {
            const QDir sub(picsDir + QLatin1Char('/') + d);
            for (const QFileInfo& f : sub.entryInfoList({QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")}, QDir::Files, QDir::Name))
            {
                auto* it = new QListWidgetItem(QIcon(f.absoluteFilePath()), QString());
                it->setData(Qt::UserRole, f.absoluteFilePath());
                it->setToolTip(f.baseName());
                grid->addItem(it);
            }
        }
    };
    connect(cats, &QListWidget::currentTextChanged, &dlg, loadCategory);
    cats->setCurrentRow(0);

    QString chosenFile;
    auto* choose_btn = new QPushButton(QStringLiteral("Choose File…"));
    connect(choose_btn, &QPushButton::clicked, &dlg, [&]() {
        const QString f = QFileDialog::getOpenFileName(
            &dlg, QStringLiteral("Choose User Picture"), QDir::homePath(),
            QStringLiteral("Images (*.png *.jpg *.jpeg *.webp)"));
        if (!f.isEmpty())
        {
            chosenFile = f;
            dlg.accept();
        }
    });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Done"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(grid, &QListWidget::currentItemChanged, &dlg, [buttons](QListWidgetItem* cur) {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(cur != nullptr);
    });
    connect(grid, &QListWidget::itemDoubleClicked, &dlg, [&](QListWidgetItem* it) {
        chosenFile = it->data(Qt::UserRole).toString();
        dlg.accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (auto* it = grid->currentItem())
            chosenFile = it->data(Qt::UserRole).toString();
        dlg.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto* top = new QHBoxLayout;
    top->addWidget(cats);
    top->addWidget(grid, 1);

    auto* bot = new QHBoxLayout;
    bot->addWidget(choose_btn);
    bot->addStretch();
    bot->addWidget(buttons);

    auto* layout = new QVBoxLayout(&dlg);
    layout->addLayout(top, 1);
    layout->addLayout(bot);

    if (dlg.exec() != QDialog::Accepted || chosenFile.isEmpty())
        return;

    const QString face = QDir::homePath() + QStringLiteral("/.face");
    QFile::remove(face);
    QFile::copy(chosenFile, face);
    refreshAvatar();
}
