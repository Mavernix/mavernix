#pragma once

#include "AquaWindow.h"
#include "Store.h"

#include <QHash>
#include <QPointer>

class QAction;
class QCheckBox;
class QDateTimeEdit;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QStackedWidget;
class QTreeWidget;
class QSplitter;
class TimeView;
class MonthView;
class MiniMonth;
class YearView;
class QLabel;
namespace Aqua {
class Segmented;
class SearchField;
class SourceList;
class PopUp;
}

class ICalWindow : public Aqua::Window {
    Q_OBJECT
public:
    enum Mode { Day, Week, Month, Year };
    static ICalWindow *instance();
    void setMode(Mode m);
    void setDate(const QDate &d);
    Q_INVOKABLE void devShow(const QString &what);

protected:
    void closeEvent(QCloseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    ICalWindow();
    void buildToolbar();
    void buildMenus();
    void fillCalendars();
    void navigate(int dir);
    void updateTitle();
    void createEvent(const QDateTime &s, const QDateTime &e, bool allDay);
    void moveOccurrence(const Occurrence &o, const QDateTime &s, const QDateTime &e);
    void deleteSelected();
    void showInspector(const Occurrence &o, const QRect &near);
    void search(const QString &text);
    void newCalendar();
    void calendarInfo(const QString &id);
    void subscribe();
    void importFile();
    void exportCalendar();
    void goToDate();
    void print();
    void showPrefs();
    QString selectedCalendar() const;
    Occurrence selectedOccurrence() const;

    Mode m_mode = Week;
    QDate m_date;
    QSplitter *m_split;
    Aqua::SourceList *m_cals;
    MiniMonth *m_mini;
    QStackedWidget *m_stack;
    TimeView *m_day, *m_week;
    MonthView *m_month;
    YearView *m_year = nullptr;
    QLabel *m_heading = nullptr;
    QWidget *m_side = nullptr;
    QTreeWidget *m_results;
    Aqua::Segmented *m_modes;
    QWidget *m_left = nullptr;
    void centreModes();
    Aqua::SearchField *m_search;
    QHash<QString, QAction *> m_act;
    Event m_clipboard;
    bool m_haveClipboard = false;
};

class EventInspector : public Aqua::Panel {
    Q_OBJECT
public:
    static void open(const Occurrence &o, const QRect &near, QWidget *parent);

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    EventInspector(const Occurrence &o, QWidget *parent);
    void apply();
    Occurrence m_occ;
    bool m_readOnly;
    bool m_deleted = false;
    QLineEdit *m_title, *m_location, *m_url;
    QCheckBox *m_allDay;
    QDateTimeEdit *m_from, *m_to;
    Aqua::PopUp *m_repeat, *m_end, *m_calendar, *m_alarm;
    QSpinBox *m_count;
    QDateTimeEdit *m_until;
    QPlainTextEdit *m_notes;
};

class Helper : public QObject {
    Q_OBJECT
public:
    Helper();

private:
    void check();
    void fire(const Occurrence &o);
    void scheduleMidnight();
    QDateTime m_last;
};
