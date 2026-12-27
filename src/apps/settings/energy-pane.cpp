#include "energy-pane.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDirIterator>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

// In minutes; "never" comes after them.
static const int stop_minutes[] = {1, 3, 5, 10, 15, 20, 25, 30, 45, 60, 75, 90, 105, 120, 180};
static const int seconds_per_minute = 60;
static const int minutes_per_hour = 60;
// Wide enough that neighbouring stops are easy to tell apart, narrow
// enough that the longer label and the longest time fit beside it.
static const int slider_width_px = 260;
// The notes under the lock tick box are no wider than this.
static const int lock_note_width_px = 340;
// How long after the last step made with the keys the times are written.
// Each write of [idle] makes the session rewrite the compositor's config,
// so holding an arrow key must not write at every stop.
static const int write_delay_ms = 500;
EnergyPane::EnergyPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();
    const auto word = [this](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    write_later = new QTimer(this);
    write_later->setSingleShot(true);
    write_later->setInterval(write_delay_ms);
    connect(write_later, &QTimer::timeout, this, &EnergyPane::write);

    for (const int minutes : stop_minutes)
    {
        stops.append(minutes * seconds_per_minute);
    }
    stops.append(0);

    auto* screen_off_row = timeSlider(QStringLiteral("screen_off_after_seconds"), screen_off);
    auto* sleep_row = timeSlider(QStringLiteral("sleep_after_seconds"), sleep);

    locks = new QCheckBox(word("energy_lock", "Lock the screen when it switches off and before sleep"));
    locks->setChecked(choices.value(QStringLiteral("idle"), QStringLiteral("lock_before_sleep")).toBool() ||
                      choices.value(QStringLiteral("idle"), QStringLiteral("lock_after_seconds")).toInt() > 0);

    // The screen switches off no later than the computer sleeps: moving one
    // slider past the other takes the other along. "Never" is the last stop.
    connect(sleep, &QSlider::valueChanged, this, [this](int stop) {
        if (screen_off->value() > stop)
        {
            screen_off->setValue(stop);
        }
    });
    connect(screen_off, &QSlider::valueChanged, this, [this](int stop) {
        if (sleep->value() < stop)
        {
            sleep->setValue(stop);
        }
    });
    // A config written by hand may have them the wrong way round: put right,
    // and so written, as a slider moved there would be.
    if (screen_off->value() > sleep->value())
    {
        screen_off->setValue(sleep->value());
    }
    connect(locks, &QCheckBox::toggled, this, [this]() { write(); });

    // Under the tick box: what it means (the config's energy_lock_note), and
    // a warning when the lock never comes by itself. Lines are broken here:
    // a label that wraps by itself asks for far more height than it fills.
    auto* lock_group = new QWidget;
    auto* lock_rows = new QVBoxLayout(lock_group);
    lock_rows->setContentsMargins(0, 0, 0, 0);
    lock_rows->setSpacing(2);
    lock_rows->addWidget(locks);
    const QString meaning = word("energy_lock_note", "");
    if (!meaning.isEmpty())
    {
        auto* meaning_label = new QLabel;
        meaning_label->setFont(scaled_font(meaning_label->font(), small_words_scale));
        meaning_label->setEnabled(false);
        meaning_label->setContentsMargins(22, 0, 0, 0);
        meaning_label->setText(in_lines_of(meaning, meaning_label->fontMetrics(), lock_note_width_px));
        lock_rows->addWidget(meaning_label);
    }
    lock_note = new QLabel;
    lock_note->setFont(scaled_font(lock_note->font(), small_words_scale));
    lock_note->setContentsMargins(22, 0, 0, 0);
    lock_rows->addWidget(lock_note);
    connect(screen_off, &QSlider::valueChanged, this, &EnergyPane::showLockNote);
    connect(sleep, &QSlider::valueChanged, this, &EnergyPane::showLockNote);
    connect(locks, &QCheckBox::toggled, this, &EnergyPane::showLockNote);

    auto* bg_pause = new QCheckBox(word("energy_background_pause", "Enable Background Pause"));
    const QVariant pauseVal = choices.value(QStringLiteral("power"), QStringLiteral("background_pause"));
    bg_pause->setChecked(pauseVal.isValid() && pauseVal.toBool());

    auto* exempt_group = new QWidget;
    auto* exempt_layout = new QVBoxLayout(exempt_group);
    exempt_layout->setContentsMargins(0, 0, 0, 0);
    exempt_layout->setSpacing(4);

    exempt_list = new QListWidget;
    exempt_list->setFixedWidth(slider_width_px + 60);
    exempt_list->setFixedHeight(104);
    const QVariant raw_exclude = choices.value(QStringLiteral("power"), QStringLiteral("background_pause_exclude"));
    for (const QString& app : raw_exclude.toStringList())
    {
        const QString trimmed = app.trimmed();
        if (!trimmed.isEmpty())
        {
            exempt_list->addItem(trimmed);
        }
    }
    exempt_layout->addWidget(exempt_list);

    auto* btn_row = new QHBoxLayout;
    btn_row->setContentsMargins(0, 0, 0, 0);
    btn_row->setSpacing(6);
    exempt_add = new QPushButton(QStringLiteral("+"));
    exempt_add->setFixedWidth(30);
    exempt_add->setToolTip(word("energy_background_pause_add", "Add an app to exempt from Background Pause"));
    exempt_remove = new QPushButton(QStringLiteral("−"));
    exempt_remove->setFixedWidth(30);
    exempt_remove->setToolTip(word("energy_background_pause_remove", "Remove selected app"));
    exempt_remove->setEnabled(false);
    btn_row->addWidget(exempt_add);
    btn_row->addWidget(exempt_remove);
    btn_row->addStretch();
    exempt_layout->addLayout(btn_row);

    auto* exempt_note = new QLabel;
    exempt_note->setFont(scaled_font(exempt_note->font(), small_words_scale));
    exempt_note->setEnabled(false);
    exempt_note->setText(
        in_lines_of(word("energy_background_pause_exempt_note",
                        "File managers, terminals, games, and apps using audio, mic, or camera are always exempt."),
            exempt_note->fontMetrics(), lock_note_width_px));
    exempt_layout->addWidget(exempt_note);

    connect(
        exempt_list, &QListWidget::currentRowChanged, this, [this](int row) { exempt_remove->setEnabled(row >= 0); });
    connect(exempt_add, &QPushButton::clicked, this, &EnergyPane::addExemption);
    connect(exempt_remove, &QPushButton::clicked, this, [this]() {
        delete exempt_list->takeItem(exempt_list->currentRow());
        saveExemptions();
    });

    exempt_group->setEnabled(bg_pause->isChecked());
    connect(bg_pause, &QCheckBox::toggled, this, [&choices, exempt_group](bool on) {
        choices.set(QStringLiteral("power"), QStringLiteral("background_pause"), on);
        exempt_group->setEnabled(on);
    });

    auto* form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setVerticalSpacing(14);
    form->addRow(word("energy_screen_off", "Switch the screen off after:"), screen_off_row);
    form->addRow(word("energy_sleep", "Put the computer to sleep after:"), sleep_row);
    form->addRow(QString(), lock_group);
    form->addRow(QString(),
        with_note(bg_pause,
            word("energy_background_pause_note",
                "Reduce CPU and disk priority of idle background apps while keeping notifications and audio active.")));
    form->addRow(word("energy_background_pause_exempt", "Exempt from Background Pause:"), exempt_group);
    showLockNote();

    // What the shell does with it (src/shell/Idle.qml); "sleep" is the
    // system's own rule, which usually sleeps.
    {
        auto* lid = new QComboBox;
        lid->addItem(word("energy_lid_sleep", "Sleep"), QStringLiteral("sleep"));
        lid->addItem(word("energy_lid_lock", "Lock the screen"), QStringLiteral("lock"));
        lid->addItem(word("energy_lid_nothing", "Do nothing"), QStringLiteral("nothing"));
        const QString chosen = choices.value(QStringLiteral("power"), QStringLiteral("lid_closed")).toString();
        lid->setCurrentIndex(qMax(0, lid->findData(chosen)));
        connect(lid, &QComboBox::activated, this, [this, lid]() {
            this->choices.set(QStringLiteral("power"), QStringLiteral("lid_closed"), lid->currentData());
        });
        // As wide as its longest choice, not as the pane.
        lid->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        form->addRow(word("energy_lid", "When the lid is closed:"), lid);

        // As a Mac with its lid shut and a screen plugged in.
        auto* lid_off = new QCheckBox(word("energy_lid_screen_off",
            "Turn off the built-in screen while the lid is closed and another screen is connected"));
        lid_off->setChecked(choices.value(QStringLiteral("power"), QStringLiteral("lid_turns_off_screen")).toBool());
        connect(lid_off, &QCheckBox::toggled, this, [this](bool on) {
            this->choices.set(QStringLiteral("power"), QStringLiteral("lid_turns_off_screen"), on);
        });
        form->addRow(QString(), lid_off);

        // Shown once UPower says this computer has a lid; asked aside, so
        // a slow or missing UPower does not hold the window up.
        form->setRowVisible(lid, false);
        form->setRowVisible(lid_off, false);
        QDBusMessage ask = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UPower"),
            QStringLiteral("/org/freedesktop/UPower"), QStringLiteral("org.freedesktop.DBus.Properties"),
            QStringLiteral("Get"));
        ask << QStringLiteral("org.freedesktop.UPower") << QStringLiteral("LidIsPresent");
        auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(ask), this);
        connect(
            watcher, &QDBusPendingCallWatcher::finished, this, [form, lid, lid_off](QDBusPendingCallWatcher* finished) {
            const QDBusPendingReply<QDBusVariant> reply = *finished;
            finished->deleteLater();
            const bool has_lid = !reply.isError() && reply.value().variant().toBool();
            form->setRowVisible(lid, has_lid);
            form->setRowVisible(lid_off, has_lid);
        });
    }
}

QHBoxLayout* EnergyPane::timeSlider(const QString& key, QSlider*& slider)
{
    const int chosen_seconds = choices.value(QStringLiteral("idle"), key).toInt();

    // The nearest stop: the config may name a time between two.
    int nearest = stops.size() - 1;
    if (chosen_seconds > 0)
    {
        nearest = 0;
        for (int stop = 0; stop < stops.size() - 1; stop++)
        {
            if (qAbs(stops[stop] - chosen_seconds) < qAbs(stops[nearest] - chosen_seconds))
            {
                nearest = stop;
            }
        }
    }

    slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, stops.size() - 1);
    slider->setPageStep(1);
    slider->setTickPosition(QSlider::TicksBelow);
    slider->setTickInterval(1);
    slider->setFixedWidth(slider_width_px);
    slider->setValue(nearest);
    auto* time = new QLabel(written(stops[nearest]));
    // As wide as the longest time, so the form does not shift as it changes.
    int widest_px = 0;
    for (const int seconds : stops)
    {
        widest_px = qMax(widest_px, time->fontMetrics().horizontalAdvance(written(seconds)));
    }
    time->setMinimumWidth(widest_px);

    // While the slider is dragged only the time beside it follows; the
    // times are written when it is let go.
    connect(slider, &QSlider::valueChanged, this, [this, time](int stop) {
        time->setText(written(stops[stop]));
        // Either slider: the other one moves along while one is dragged.
        if (!screen_off->isSliderDown() && !sleep->isSliderDown())
        {
            write_later->start();
        }
    });
    connect(slider, &QSlider::sliderReleased, this, [this]() {
        write_later->stop();
        write();
    });

    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    row->addWidget(slider);
    row->addWidget(time);
    row->addStretch();
    return row;
}

EnergyPane::~EnergyPane()
{
    // A step made just before the window closed.
    if (write_later->isActive())
    {
        write();
    }
}

void EnergyPane::write()
{
    const int screen_off_seconds = stops[screen_off->value()];
    choices.set(QStringLiteral("idle"), QStringLiteral("sleep_after_seconds"), stops[sleep->value()]);
    choices.set(QStringLiteral("idle"), QStringLiteral("screen_off_after_seconds"), screen_off_seconds);
    choices.set(
        QStringLiteral("idle"), QStringLiteral("lock_after_seconds"), locks->isChecked() ? screen_off_seconds : 0);
    choices.set(QStringLiteral("idle"), QStringLiteral("lock_before_sleep"), locks->isChecked());
}

QString EnergyPane::written(int seconds) const
{
    const auto word = [this](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    if (seconds <= 0)
    {
        return word("energy_never", "Never");
    }

    const int minutes = seconds / seconds_per_minute;
    const int hours = minutes / minutes_per_hour;
    const int minutes_left = minutes % minutes_per_hour;

    QStringList parts;
    if (hours == 1)
    {
        parts << word("energy_hour", "%1 hour").arg(hours);
    }
    else if (hours > 1)
    {
        parts << word("energy_hours", "%1 hours").arg(hours);
    }
    if (minutes_left == 1)
    {
        parts << word("energy_minute", "%1 minute").arg(minutes_left);
    }
    else if (minutes_left > 1)
    {
        parts << word("energy_minutes", "%1 minutes").arg(minutes_left);
    }

    return parts.join(QLatin1Char(' '));
}

void EnergyPane::showLockNote()
{
    // "Never" is the last stop of both sliders.
    const int never = stops.size() - 1;
    const bool never_idle = screen_off->value() == never && sleep->value() == never;
    lock_note->setVisible(locks->isChecked() && never_idle);
    const QString warning =
        words
            .value(QStringLiteral("energy_lock_never"),
                QStringLiteral(
                    "The screen never switches off and the computer never sleeps, so it won't lock by itself. "
                    "Lock it any time from the menu bar."))
            .toString();
    lock_note->setText(in_lines_of(warning, lock_note->fontMetrics(), lock_note_width_px));
}

void EnergyPane::saveExemptions()
{
    QStringList items;
    for (int i = 0; i < exempt_list->count(); ++i)
    {
        const QString text = exempt_list->item(i)->text().trimmed();
        if (!text.isEmpty() && !items.contains(text, Qt::CaseInsensitive))
        {
            items.append(text);
        }
    }
    choices.set(QStringLiteral("power"), QStringLiteral("background_pause_exclude"), items);
}

void EnergyPane::addExemption()
{
    const auto word = [this](const char* key, const char* fallback) {
        return words.value(QLatin1String(key), QString::fromUtf8(fallback)).toString();
    };

    QDialog dialog(this);
    dialog.setWindowTitle(word("energy_background_pause_add_title", "Add Exemption"));
    dialog.resize(360, 420);

    auto* layout = new QVBoxLayout(&dialog);
    auto* filter = new QLineEdit;
    filter->setPlaceholderText(word("energy_background_pause_filter", "Search or enter app ID..."));
    layout->addWidget(filter);

    auto* picker = new QListWidget;
    picker->setIconSize(QSize(24, 24));
    layout->addWidget(picker);

    QMap<QString, QPair<QString, QString>> found;
    QMap<QString, QString> icons;
    for (const QString& dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
    {
        QDirIterator it(dir, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            const QString path = it.next();
            QSettings desktop(path, QSettings::IniFormat);
            desktop.beginGroup(QStringLiteral("Desktop Entry"));
            if (desktop.value(QStringLiteral("Type")).toString() != QLatin1String("Application") ||
                desktop.value(QStringLiteral("NoDisplay")).toBool() || desktop.value(QStringLiteral("Hidden")).toBool())
            {
                continue;
            }
            const QString name = desktop.value(QStringLiteral("Name")).toString().trimmed();
            const QString icon = desktop.value(QStringLiteral("Icon")).toString().trimmed();
            const QString id = QFileInfo(path).completeBaseName();
            if (name.isEmpty() || id.isEmpty())
            {
                continue;
            }
            const QString sortKey = name.toLower() + QLatin1Char('\0') + id.toLower();
            if (!found.contains(sortKey))
            {
                found.insert(sortKey, {name, id});
                if (!icon.isEmpty())
                {
                    icons.insert(id, icon);
                }
            }
        }
    }

    for (auto it = found.constBegin(); it != found.constEnd(); ++it)
    {
        const QString& display = it.value().first;
        const QString& id = it.value().second;
        auto* item = new QListWidgetItem(display + QStringLiteral("  (") + id + QStringLiteral(")"), picker);
        item->setData(Qt::UserRole, id);
        if (icons.contains(id))
        {
            const QIcon ic = QIcon::fromTheme(icons.value(id));
            if (!ic.isNull())
            {
                item->setIcon(ic);
            }
        }
    }

    connect(filter, &QLineEdit::textChanged, picker, [picker](const QString& text) {
        const QString needle = text.trimmed().toLower();
        for (int i = 0; i < picker->count(); ++i)
        {
            auto* item = picker->item(i);
            item->setHidden(!needle.isEmpty() && !item->text().toLower().contains(needle));
        }
    });
    connect(picker, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    QString chosen;
    if (auto* item = picker->currentItem(); item && !item->isHidden())
    {
        chosen = item->data(Qt::UserRole).toString();
    }
    else
    {
        chosen = filter->text().trimmed();
    }

    if (chosen.isEmpty())
    {
        return;
    }
    for (int i = 0; i < exempt_list->count(); ++i)
    {
        if (exempt_list->item(i)->text().compare(chosen, Qt::CaseInsensitive) == 0)
        {
            exempt_list->setCurrentRow(i);
            return;
        }
    }
    exempt_list->addItem(chosen);
    exempt_list->setCurrentRow(exempt_list->count() - 1);
    saveExemptions();
}
