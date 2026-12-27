#include "moved-pane.hpp"

#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

// The gallery of whole desktops and their features (src/apps/setups/).
static const QString setups_command = QStringLiteral("mavernix-setups");

MovedPane::MovedPane(const Choices& choices, const QString& name, const QString& place, QWidget* parent)
    : QWidget(parent)
{
    const QVariantMap words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();

    auto* note = new QLabel;
    note->setText(in_lines_of(
        words.value(name + QStringLiteral("_moved"), QStringLiteral("Each setup has its own. You find them in Setups."))
            .toString(),
        note->fontMetrics(), intro_width_px));
    note->setAlignment(Qt::AlignHCenter);

    auto* open = new QPushButton(words.value(QStringLiteral("open_setups"), QStringLiteral("Open Setups…")).toString());
    connect(open, &QPushButton::clicked, this, [place]() { QProcess::startDetached(setups_command, {place}); });

    auto* rows = new QVBoxLayout(this);
    rows->setSpacing(pane_spacing_px);
    rows->addWidget(note);
    rows->addWidget(open, 0, Qt::AlignHCenter);
}
