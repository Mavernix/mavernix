// The Accessibility pane: transparency, shake-to-find cursor, cursor size, and visual alert.

#pragma once

#include <QWidget>

class Choices;
class QCheckBox;
class QSlider;

class AccessibilityPane : public QWidget
{
    Q_OBJECT

  public:
    AccessibilityPane(Choices& choices, QWidget* parent = nullptr);

  private:
    Choices& choices;
    QCheckBox* reduce_transparency = nullptr;
    QCheckBox* shake_to_find = nullptr;
    QSlider* cursor_size = nullptr;
    bool loading = false;
};
