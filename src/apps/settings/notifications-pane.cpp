#include "notifications-pane.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

NotificationsPane::NotificationsPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    const QVariantMap words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();
    const auto word = [&words](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    auto* rows = new QVBoxLayout(this);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(pane_spacing_px);

    mountain_lion = new QCheckBox(word("notifications_show_banners", "Show notification banners"));
    connect(mountain_lion, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("notifications"), QStringLiteral("enabled"), on); });

    launch = new QComboBox;
    launch->setMinimumWidth(200);
    launch->addItem(word("notifications_previews_always", "Always"), QStringLiteral("always"));
    launch->addItem(word("notifications_previews_unlocked", "When unlocked"), QStringLiteral("unlocked"));
    launch->addItem(word("notifications_previews_never", "Never"), QStringLiteral("never"));
    connect(launch, &QComboBox::activated, this, [this](int index) {
        this->choices.set(
            QStringLiteral("notifications"), QStringLiteral("show_previews"), launch->itemData(index).toString());
    });

    sidebar_style = new QComboBox;
    sidebar_style->addItem(word("notifications_sidebar_rounded", "Rounded"), QStringLiteral("rounded"));
    sidebar_style->addItem(word("notifications_sidebar_square", "Square"), QStringLiteral("square"));
    connect(sidebar_style, &QComboBox::activated, this, [this](int index) {
        this->choices.set(
            QStringLiteral("notifications"), QStringLiteral("sidebar_style"), sidebar_style->itemData(index).toString());
    });

    auto* form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->addRow(QString(), mountain_lion);
    auto* preview_row = new QHBoxLayout;
    preview_row->addWidget(launch);
    preview_row->addStretch();
    form->addRow(word("notifications_previews", "Show previews:"), preview_row);
    auto* style_row = new QHBoxLayout;
    style_row->addWidget(sidebar_style);
    style_row->addStretch();
    form->addRow(word("notifications_sidebar_style", "Sidebar items:"), style_row);
    rows->addLayout(form);

    const QString choices_file = choices.userChoicesFile();
    watcher = new QFileSystemWatcher(this);
    watcher->addPath(QFileInfo(choices_file).absolutePath());
    auto follow = [this, choices_file]() {
        if (QFileInfo::exists(choices_file) && !watcher->files().contains(choices_file))
        {
            watcher->addPath(choices_file);
        }
        showCurrent();
    };
    follow();
    connect(watcher, &QFileSystemWatcher::fileChanged, this, follow);
    connect(watcher, &QFileSystemWatcher::directoryChanged, this, follow);
}

void NotificationsPane::showCurrent()
{
    const QSignalBlocker banner_blocker(mountain_lion);
    const QSignalBlocker preview_blocker(launch);
    const QSignalBlocker style_blocker(sidebar_style);

    const QVariant on = choices.value(QStringLiteral("notifications"), QStringLiteral("enabled"));
    mountain_lion->setChecked(!on.isValid() || on.toBool());

    const QString preview = choices.value(QStringLiteral("notifications"), QStringLiteral("show_previews")).toString();
    const int p_idx = launch->findData(preview);
    launch->setCurrentIndex(p_idx >= 0 ? p_idx : 0);

    const QString style = choices.value(QStringLiteral("notifications"), QStringLiteral("sidebar_style")).toString();
    sidebar_style->setCurrentIndex(style == QLatin1String("square") ? 1 : 0);
}
