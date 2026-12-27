#pragma once

#include "AquaWindow.h"

#include <QPointer>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSlider;
class QSpinBox;
class QDoubleSpinBox;
class QTextEdit;
namespace Aqua {
class PopUp;
class SearchField;
}

class FontPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static FontPanel *instance();
    void syncFrom(QTextEdit *editor);

private:
    FontPanel();
    void fillFamilies();
    void fillTypefaces();
    void apply();

    QListWidget *m_collections, *m_families, *m_faces, *m_sizes;
    QLineEdit *m_sizeField;
    QSlider *m_sizeSlider;
    Aqua::SearchField *m_search;
    QLabel *m_preview;
    bool m_syncing = false;
};

class FindPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static FindPanel *instance();
    void findNext(bool backwards = false);
    void useSelection();
    void showPanel();

private:
    FindPanel();
    bool findIn(QTextEdit *e, bool backwards, bool wrap);
    QLineEdit *m_find, *m_replace;
    Aqua::PopUp *m_mode;
    QCheckBox *m_ignoreCase, *m_wrap;
    QCheckBox *m_selectionOnly;
    QLabel *m_status;
};

class SpacingPanel : public Aqua::Panel {
    Q_OBJECT
public:
    explicit SpacingPanel(QTextEdit *editor);

private:
    QDoubleSpinBox *m_multiple, *m_before, *m_after;
    QPointer<QTextEdit> m_editor;
};

class PrefsWindow : public Aqua::Panel {
    Q_OBJECT
public:
    static void showPrefs();

private:
    PrefsWindow();
};
