#pragma once

#include <QList>

#include "AquaWindow.h"
#include "Sampler.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QVector>

class QLabel;
class QStandardItem;
class QStandardItemModel;
class QSortFilterProxyModel;
class QTreeView;
class QTimer;
class QRadioButton;
class QStackedWidget;
namespace Aqua {
class PopUp;
class Segmented;
class SearchField;
}

class HistoryGraph : public QWidget {
    Q_OBJECT
public:
    enum Style { Stacked, Mirrored };
    explicit HistoryGraph(Style style, QWidget *parent = nullptr);
    void setColors(const QColor &a, const QColor &b) { m_a = a, m_b = b; }
    void add(double a, double b);
    void setFixedMax(double m) { m_fixedMax = m; }
    void setUnit(const QString &u) { m_unit = u; }
    void setCaption(const QString &c) { m_caption = c, m_light = true; update(); }
    void clear();
    QSize sizeHint() const override { return {260, 90}; }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    Style m_style;
    QColor m_a, m_b;
    QVector<double> m_av, m_bv;
    double m_fixedMax = 0;
    QString m_unit;
    QString m_caption;
    bool m_light = false;
};

class PieChart : public QWidget {
    Q_OBJECT
public:
    explicit PieChart(QWidget *parent = nullptr);
    void setSlices(const QList<QPair<double, QColor>> &slices, const QString &caption);
    QSize sizeHint() const override { return {150, 120}; }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QList<QPair<double, QColor>> m_slices;
    QString m_caption;
};

class Monitor : public Aqua::Window {
    Q_OBJECT
public:
    Monitor();
    static Monitor *instance();
    Sampler *sampler() const { return m_sampler; }

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    QList<QWidget *> m_needSelection;
    enum Column { ColPid, ColName, ColUser, ColCpu, ColThreads, ColReal, ColKind, ColVirtual, ColShared, ColPrivate, ColCpuTime,
                  ColWakeups, ColWritten, ColRead, ColEnergy, ColSent, ColRcvd, ColCount };
    enum Show { AllProcesses, AllHierarchically, MyProcesses, SystemProcesses, OtherUserProcesses, ActiveProcesses,
                InactiveProcesses, WindowedProcesses, SelectedProcesses };

    void buildToolbar();
    void buildMenus();
    QWidget *buildBottom();
    QWidget *buildBottomMavericks();
    void buildToolbarMavericks();
    void setTab(int tab);
    void updateTitle();
    void updateBattery();
    void refresh();
    void rebuildModel();
    void updateRow(QList<QStandardItem *> row, const ProcInfo &p);
    QList<QStandardItem *> makeRow(const ProcInfo &p);
    bool accepts(const ProcInfo &p) const;
    QList<int> selectedPids() const;
    void quitSelected();
    void inspectSelected();
    void sampleSelected();
    void sendSignal();
    void setInterval(int ms);
    void updateBottom();

    Sampler *m_sampler;
    QTimer *m_timer;
    QStandardItemModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QTreeView *m_view;
    Aqua::PopUp *m_show;
    Aqua::SearchField *m_filter;
    QHash<int, QStandardItem *> m_rows;
    QSet<int> m_selectedFilter;
    bool m_hier = false;
    uint m_uid;

    QHash<QString, QLabel *> m_values;
    HistoryGraph *m_cpuGraph, *m_diskGraph, *m_netGraph;
    PieChart *m_memPie, *m_diskPie;
    Aqua::PopUp *m_diskPopup;
    QRadioButton *m_diskData, *m_netData;
    QHash<QString, QAction *> m_act;

    bool m_mav = false;
    int m_tab = 0;
    bool m_diskBytes = true, m_netBytes = true;
    Aqua::Segmented *m_tabs = nullptr;
    QStackedWidget *m_pages = nullptr;
    HistoryGraph *m_memGraph = nullptr, *m_energyGraph = nullptr, *m_batteryGraph = nullptr;
    QHash<int, qint64> m_ctx;
    double m_energySum = 0;
    qint64 m_onBatterySince = 0;
};

class CpuHistory : public Aqua::Panel {
    Q_OBJECT
public:
    explicit CpuHistory(Sampler *s);

private:
    QList<HistoryGraph *> m_graphs;
};

class CpuUsage : public Aqua::Panel {
    Q_OBJECT
public:
    explicit CpuUsage(Sampler *s);
};

class ProcessInspector : public Aqua::Panel {
    Q_OBJECT
public:
    ProcessInspector(Sampler *s, int pid);

private:
    void refresh();
    Sampler *m_s;
    int m_pid;
    QHash<QString, QLabel *> m_v;
    class QListWidget *m_files;
};
