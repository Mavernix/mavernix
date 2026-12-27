// A pane whose settings are each setup's own and so are in the Setups window
// (docs/features.md): it says so, and opens them there.

#pragma once

#include <QString>
#include <QWidget>

class Choices;

class MovedPane : public QWidget
{
    Q_OBJECT

  public:
    // `name` is the pane's, for its words; `place` where Setups opens.
    MovedPane(const Choices& choices, const QString& name, const QString& place, QWidget* parent = nullptr);
};
