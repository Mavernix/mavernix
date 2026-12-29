#include "dock-pane.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QRegularExpression>
#include <QScreen>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

DockPane::DockPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    const QVariantMap words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();
    const auto word = [&words](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    const QVariantMap dock_looks = choices.themeTable(QStringLiteral("dock"));
    const int smallest = dock_looks.value(QStringLiteral("smallest_icon_size"), 16).toInt();
    const int largest = dock_looks.value(QStringLiteral("largest_icon_size"), 128).toInt();
    // Wide enough to be set finely.
    const int slider_width = 200;

    size = new QSlider(Qt::Horizontal);
    size->setRange(smallest, largest);
    size->setValue(currentIconSize());
    size->setMinimumWidth(slider_width);
    connect(size, &QSlider::valueChanged, this,
        [this](int value) { this->choices.set(QStringLiteral("dock"), QStringLiteral("icon_size"), value); });

    magnification = new QCheckBox(word("dock_magnification", "Enlarge under the pointer:"));
    magnification->setChecked(choices.value(QStringLiteral("dock"), QStringLiteral("magnification")).toBool());

    magnified_size = new QSlider(Qt::Horizontal);
    magnified_size->setRange(smallest, largest);
    const QVariant chosen_largest = choices.value(QStringLiteral("dock"), QStringLiteral("largest_icon_size"));
    magnified_size->setValue(chosen_largest.isValid() ? chosen_largest.toInt() : largest);
    magnified_size->setMinimumWidth(slider_width);
    magnified_size->setEnabled(magnification->isChecked());
    connect(magnified_size, &QSlider::valueChanged, this,
        [this](int value) { this->choices.set(QStringLiteral("dock"), QStringLiteral("largest_icon_size"), value); });
    connect(magnification, &QCheckBox::toggled, this, [this](bool on) {
        magnified_size->setEnabled(on);
        this->choices.set(QStringLiteral("dock"), QStringLiteral("magnification"), on);
    });

    hides = new QCheckBox(word("dock_autohide", "Hide the dock until the pointer is at the screen's edge"));
    hides->setChecked(choices.value(QStringLiteral("dock"), QStringLiteral("autohide")).toBool());
    connect(hides, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("dock"), QStringLiteral("autohide"), on); });

    // Labels in one column, ending where the controls begin.
    auto* form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->addRow(word("dock_size", "Size:"),
        with_end_words(size, word("dock_size_small", "Small"), word("dock_size_large", "Large")));
    form->addRow(magnification,
        with_end_words(magnified_size, word("dock_magnification_min", "Min"), word("dock_magnification_max", "Max")));
    form->addRow(QString(), hides);

    minimize_effect = new QComboBox;
    minimize_effect->addItem(word("dock_minimize_genie", "Genie effect"), QStringLiteral("genie"));
    minimize_effect->addItem(word("dock_minimize_scale", "Scale effect"), QStringLiteral("scale"));
    connect(minimize_effect, &QComboBox::currentIndexChanged, this, [this]() {
        this->choices.set(
            QStringLiteral("window"), QStringLiteral("minimize_effect"), minimize_effect->currentData().toString());
    });
    form->addRow(word("dock_minimize_effect", "Minimize windows using:"), minimize_effect);

    click_minimizes =
        new QCheckBox(word("dock_click_minimizes", "Click the front program's icon to minimize its window"));
    connect(click_minimizes, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("dock"), QStringLiteral("click_minimizes"), on); });
    form->addRow(QString(), click_minimizes);

    minimize_into_icon = new QCheckBox(word("dock_minimize_into_app_icon", "Minimize windows into application icon"));
    connect(minimize_into_icon, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("dock"), QStringLiteral("minimize_into_app_icon"), on); });
    form->addRow(QString(), minimize_into_icon);

    // Effects the original didn't have, or had otherwise; all off at first.
    // The compositor follows at once (the shell restarts for them).
    auto* reflections = new QCheckBox(word("dock_window_reflections", "Reflect windows in the Dock's glass"));
    reflections->setChecked(choices.value(QStringLiteral("dock"), QStringLiteral("window_reflections")).toBool());
    connect(reflections, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("dock"), QStringLiteral("window_reflections"), on); });
    form->addRow(QString(), reflections);

    // How strongly windows show in the glass ([dock] window_reflection_opacity); the shell follows.
    const QVariant chosen_reflection =
        choices.value(QStringLiteral("dock"), QStringLiteral("window_reflection_opacity"));
    auto* reflection_strength = stops_slider({0.15, 0.25, 0.35, 0.45, 0.55, 0.65, 0.75},
        chosen_reflection.isValid() ? chosen_reflection.toDouble() : 0.35, [this](double value) {
        this->choices.set(QStringLiteral("dock"), QStringLiteral("window_reflection_opacity"), value);
    });
    auto* reflection_row = with_end_words(
        reflection_strength, word("dock_reflection_faint", "Faint"), word("dock_reflection_strong", "Strong"));
    reflection_row->setEnabled(reflections->isChecked());
    connect(reflections, &QCheckBox::toggled, reflection_row, &QWidget::setEnabled);
    form->addRow(word("dock_reflection_strength", "Reflections:"), reflection_row);

    auto* dock_blur = new QCheckBox(word("dock_blur", "Blur behind the Dock"));
    dock_blur->setChecked(choices.value(QStringLiteral("blur"), QStringLiteral("dock_shelf")).toBool());
    connect(dock_blur, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("blur"), QStringLiteral("dock_shelf"), on); });
    form->addRow(QString(), dock_blur);

    const QVariant chosen_dock_opacity = choices.value(QStringLiteral("blur"), QStringLiteral("dock_opacity"));
    const double dock_opacity_val =
        chosen_dock_opacity.isValid()
            ? chosen_dock_opacity.toDouble()
            : choices.themeTable(QStringLiteral("blur")).value(QStringLiteral("dock_opacity"), 1.0).toDouble();
    auto* dock_opacity = stops_slider({0.25, 0.4, 0.55, 0.7, 0.85, 1.0}, dock_opacity_val,
        [this](double value) { this->choices.set(QStringLiteral("blur"), QStringLiteral("dock_opacity"), value); });
    form->addRow(word("dock_opacity", "Dock opacity:"),
        with_end_words(dock_opacity, word("dock_opacity_clear", "Clear"), word("dock_opacity_solid", "Solid")));

    // The menu bar: which items show at its right end, and the clock's hours.
    // The shell follows at once.
    const QVariantMap item_names = words.value(QStringLiteral("menu_bar_items")).toMap();
    const QStringList listed = choices.value(QStringLiteral("panel"), QStringLiteral("right")).toStringList();
    // In two columns, so that the list stays short.
    auto* items = new QWidget;
    auto* item_rows = new QGridLayout(items);
    item_rows->setContentsMargins(0, 0, 0, 0);
    item_rows->setVerticalSpacing(2);
    item_rows->setHorizontalSpacing(18);
    const int per_column = (listed.size() + 1) / 2;
    int place = 0;
    for (const QString& name : listed)
    {
        // Items without a friendly name (a custom one) keep their own.
        auto* shown = new QCheckBox(item_names.value(name, name).toString());
        shown->setChecked(
            !choices.value(QStringLiteral("panel"), QStringLiteral("hidden")).toStringList().contains(name));
        connect(shown, &QCheckBox::toggled, this, [this, name](bool on) {
            QStringList hidden = this->choices.value(QStringLiteral("panel"), QStringLiteral("hidden")).toStringList();
            hidden.removeAll(name);
            if (!on)
            {
                hidden.append(name);
            }
            this->choices.set(QStringLiteral("panel"), QStringLiteral("hidden"), hidden);
        });
        item_rows->addWidget(shown, place % per_column, place / per_column);
        place++;
    }
    form->addRow(word("menu_bar_show", "Show in the menu bar:"), items);

    // Hours as 13:00 or as 1:00 PM; the rest of the theme's format stays.
    const QString format = choices.value(QStringLiteral("panel"), QStringLiteral("clock_format")).toString();
    auto* day_hours = new QCheckBox(word("menu_bar_24_hours", "Show the time with 24 hours"));
    day_hours->setChecked(!format.contains(QLatin1String("AP"), Qt::CaseInsensitive));
    connect(day_hours, &QCheckBox::toggled, this, [this](bool on) {
        QString changed = this->choices.value(QStringLiteral("panel"), QStringLiteral("clock_format")).toString();
        if (on)
        {
            changed.replace(QRegularExpression(QStringLiteral(" ?[Aa][Pp]")), QString());
            changed.replace(QRegularExpression(QStringLiteral("\\bh{1,2}\\b")), QStringLiteral("HH"));
        }
        else
        {
            changed.replace(QRegularExpression(QStringLiteral("\\bH{1,2}\\b")), QStringLiteral("h"));
            changed += QStringLiteral(" AP");
        }
        this->choices.set(QStringLiteral("panel"), QStringLiteral("clock_format"), changed);
    });
    form->addRow(QString(), day_hours);

    // Seconds after the minutes ("HH:mm:ss"), as on OS X; the clock then
    // ticks every second.
    const QRegularExpression seconds_part(QStringLiteral(":ss?\\b"));
    auto* seconds = new QCheckBox(word("menu_bar_seconds", "Show seconds"));
    seconds->setChecked(format.contains(seconds_part));
    connect(seconds, &QCheckBox::toggled, this, [this, seconds_part](bool on) {
        QString changed = this->choices.value(QStringLiteral("panel"), QStringLiteral("clock_format")).toString();
        changed.remove(seconds_part);
        if (on)
        {
            changed.replace(QRegularExpression(QStringLiteral("\\bmm\\b")), QStringLiteral("mm:ss"));
        }
        this->choices.set(QStringLiteral("panel"), QStringLiteral("clock_format"), changed);
    });
    form->addRow(QString(), seconds);

    // Only a translucent menu bar (the Desktop pane's checkbox) shows it.
    auto* menu_bar_blur = new QCheckBox(word("menu_bar_blur", "Blur menu bar"));
    menu_bar_blur->setChecked(choices.value(QStringLiteral("blur"), QStringLiteral("menu_bar")).toBool());
    connect(menu_bar_blur, &QCheckBox::toggled, this,
        [this](bool on) { this->choices.set(QStringLiteral("blur"), QStringLiteral("menu_bar"), on); });
    form->addRow(QString(), menu_bar_blur);

    // How far both blurs reach ([blur] offset); the theme's until chosen.
    const QVariant chosen_blur = choices.value(QStringLiteral("blur"), QStringLiteral("offset"));
    const double blur_reach =
        chosen_blur.isValid()
            ? chosen_blur.toDouble()
            : choices.themeTable(QStringLiteral("blur")).value(QStringLiteral("offset"), 1.7).toDouble();
    auto* blur_amount = stops_slider({0.5, 1.0, 1.7, 2.5, 3.5, 5.0, 7.0}, blur_reach,
        [this](double value) { this->choices.set(QStringLiteral("blur"), QStringLiteral("offset"), value); });
    auto* blur_row = with_end_words(blur_amount, word("blur_light", "Light"), word("blur_strong", "Strong"));
    const auto show_blur_row = [blur_row, dock_blur, menu_bar_blur]() {
        blur_row->setEnabled(dock_blur->isChecked() || menu_bar_blur->isChecked());
    };
    show_blur_row();
    connect(dock_blur, &QCheckBox::toggled, blur_row, show_blur_row);
    connect(menu_bar_blur, &QCheckBox::toggled, blur_row, show_blur_row);
    form->addRow(word("blur_amount", "Blur:"), blur_row);
    // Only where the desktop lets that surface blur ([blur] panel and dock,
    // Sea Lion's); elsewhere the boxes would change nothing.
    const bool panel_can_blur = choices.value(QStringLiteral("blur"), QStringLiteral("panel")).toBool();
    const bool dock_can_blur = choices.value(QStringLiteral("blur"), QStringLiteral("dock")).toBool();
    form->setRowVisible(menu_bar_blur, panel_can_blur);
    form->setRowVisible(dock_blur, dock_can_blur);
    form->setRowVisible(blur_row, panel_can_blur || dock_can_blur);

    // How long a notification's banner stays ([notifications] banner_seconds); the shell follows.
    const QVariant chosen_seconds = choices.value(QStringLiteral("notifications"), QStringLiteral("banner_seconds"));
    auto* banner_time = stops_slider(
        {2, 3, 4, 5, 7, 10, 15, 20}, chosen_seconds.isValid() ? chosen_seconds.toDouble() : 5, [this](double value) {
        this->choices.set(QStringLiteral("notifications"), QStringLiteral("banner_seconds"), qRound(value));
    });
    form->addRow(word("banner_time", "Notification banners stay:"),
        with_end_words(banner_time, word("banner_time_short", "Briefly"), word("banner_time_long", "Long")));

    // The folder is watched too, for a choices file replaced whole or not
    // there yet (as in the Extensions pane).
    watcher = new QFileSystemWatcher(this);
    watcher->addPath(QFileInfo(choices.userChoicesFile()).absolutePath());
    auto follow = [this]() {
        // Another setup's file, if the desktop was switched meanwhile.
        this->choices.followSwitch();
        const QString choices_file = this->choices.userChoicesFile();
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

void DockPane::showCurrent()
{
    // Shown without being written back.
    const QSignalBlocker size_blocker(size);
    const QSignalBlocker magnification_blocker(magnification);
    const QSignalBlocker magnified_size_blocker(magnified_size);
    const QSignalBlocker hides_blocker(hides);
    const QSignalBlocker minimize_effect_blocker(minimize_effect);
    const QSignalBlocker click_minimizes_blocker(click_minimizes);
    const QSignalBlocker minimize_into_icon_blocker(minimize_into_icon);

    size->setValue(currentIconSize());
    magnification->setChecked(choices.current(QStringLiteral("dock"), QStringLiteral("magnification")).toBool());
    magnified_size->setEnabled(magnification->isChecked());
    const QVariant chosen_largest = choices.current(QStringLiteral("dock"), QStringLiteral("largest_icon_size"));
    if (chosen_largest.isValid())
    {
        magnified_size->setValue(chosen_largest.toInt());
    }
    hides->setChecked(choices.current(QStringLiteral("dock"), QStringLiteral("autohide")).toBool());
    QString effect = choices.current(QStringLiteral("window"), QStringLiteral("minimize_effect")).toString();
    if (effect.isEmpty())
    {
        effect = choices.themeTable(QStringLiteral("animation"))
                     .value(QStringLiteral("minimize"))
                     .toMap()
                     .value(QStringLiteral("kind"), QStringLiteral("genie"))
                     .toString();
    }
    const int effect_index = minimize_effect->findData(effect);
    if (effect_index >= 0)
    {
        minimize_effect->setCurrentIndex(effect_index);
    }
    click_minimizes->setChecked(choices.current(QStringLiteral("dock"), QStringLiteral("click_minimizes")).toBool());
    const QVariant min_into_icon = choices.current(QStringLiteral("dock"), QStringLiteral("minimize_into_app_icon"));
    minimize_into_icon->setChecked(min_into_icon.isValid() && min_into_icon.toBool());
}

int DockPane::currentIconSize() const
{
    const QVariant chosen = choices.current(QStringLiteral("dock"), QStringLiteral("icon_size"));
    if (chosen.isValid())
    {
        return chosen.toInt();
    }

    // The theme's size, or its smaller one on a low screen: the dock's own
    // rule (src/shell/DockLayout.js, iconSize).
    const QVariantMap looks = choices.themeTable(QStringLiteral("dock"));
    const int screen_height = QGuiApplication::primaryScreen()->size().height();
    if (looks.contains(QStringLiteral("compact_icon_size")) &&
        screen_height <= looks.value(QStringLiteral("compact_up_to_height")).toInt())
    {
        return looks.value(QStringLiteral("compact_icon_size")).toInt();
    }

    return looks.value(QStringLiteral("icon_size")).toInt();
}
