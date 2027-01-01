#include "accessibility-pane.hpp"

#include <QCheckBox>
#include <QFormLayout>
#include <QSlider>

#include "choices.hpp"
#include "pane-parts.hpp"

AccessibilityPane::AccessibilityPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    reduce_transparency = new QCheckBox(QStringLiteral("Reduce transparency"));
    shake_to_find = new QCheckBox(QStringLiteral("Shake mouse pointer to locate"));
    cursor_size = new QSlider(Qt::Horizontal);
    cursor_size->setRange(24, 48);
    cursor_size->setSingleStep(4);
    cursor_size->setPageStep(8);
    cursor_size->setFixedWidth(220);

    loading = true;
    const QVariant menuBlur = choices.value(QStringLiteral("blur"), QStringLiteral("menu_bar"));
    const QVariant dockBlur = choices.value(QStringLiteral("blur"), QStringLiteral("dock_shelf"));
    reduce_transparency->setChecked((menuBlur.isValid() && !menuBlur.toBool()) && (dockBlur.isValid() && !dockBlur.toBool()));

    const QVariant shakeVal = choices.value(QStringLiteral("input"), QStringLiteral("shake_to_find"));
    shake_to_find->setChecked(shakeVal.isValid() ? shakeVal.toBool() : true);

    const int curSz = choices.value(QStringLiteral("cursors"), QStringLiteral("size")).toInt();
    cursor_size->setValue(curSz >= 24 && curSz <= 48 ? curSz : 24);
    loading = false;

    connect(reduce_transparency, &QCheckBox::toggled, this, [this](bool on) {
        if (loading)
            return;
        this->choices.set(QStringLiteral("blur"), QStringLiteral("menu_bar"), !on);
        this->choices.set(QStringLiteral("blur"), QStringLiteral("dock_shelf"), !on);
    });

    connect(shake_to_find, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            this->choices.set(QStringLiteral("input"), QStringLiteral("shake_to_find"), on);
    });

    follow_slider(cursor_size, 250, [this](int val) {
        if (!loading)
            this->choices.set(QStringLiteral("cursors"), QStringLiteral("size"), val);
    });

    auto* form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setVerticalSpacing(14);
    form->addRow(QStringLiteral("Display:"), reduce_transparency);
    form->addRow(QStringLiteral("Pointer:"), shake_to_find);
    form->addRow(QStringLiteral("Cursor size:"), with_end_words(cursor_size, QStringLiteral("Normal"), QStringLiteral("Large")));
}
