// The Language & Region pane: system locale, temperature unit, and first day of week.

#pragma once

#include <QWidget>

class Choices;
class QComboBox;
class QLabel;

class LocalePane : public QWidget
{
    Q_OBJECT

  public:
    LocalePane(Choices& choices, QWidget* parent = nullptr);

  private:
    Choices& choices;
    QComboBox* locale_box = nullptr;
    QComboBox* temp_box = nullptr;
    QComboBox* week_box = nullptr;
    QLabel* error_label = nullptr;
    bool loading = false;
};
