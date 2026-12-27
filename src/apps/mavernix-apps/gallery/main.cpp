#include "AquaPaint.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"
#include "AquaWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Gallery"));
    Aqua::install();
    Aqua::Window w;
    w.setTitle(QStringLiteral("Aqua Gallery"));
    QMenu *m = w.menuBar()->addMenu(QStringLiteral("File"));
    m->addAction(QStringLiteral("New"), QKeySequence::New);
    m->addAction(QStringLiteral("Open…"), QKeySequence::Open);
    m->addSeparator();
    m->addAction(QStringLiteral("Save As…"), QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    w.menuBar()->addMenu(QStringLiteral("Edit"));
    w.publishMenus();

    auto *tb = w.titleBar()->toolbarLayout();
    auto *nav = new Aqua::Segmented(Aqua::Segmented::Momentary);
    nav->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { Aqua::Paint::triangle(p, r.center(), 9, Qt::LeftArrow, c); }, 28);
    nav->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { Aqua::Paint::triangle(p, r.center(), 9, Qt::RightArrow, c); }, 28);
    tb->addWidget(new Aqua::ToolItem(nav, QStringLiteral("Back")));
    auto *view = new Aqua::Segmented(Aqua::Segmented::SelectOne);
    view->addSegment(QStringLiteral("Day"), 44);
    view->addSegment(QStringLiteral("Week"), 50);
    view->addSegment(QStringLiteral("Month"), 54);
    view->setSelected(1);
    tb->addWidget(new Aqua::ToolItem(view, QStringLiteral("View")));
    tb->addWidget(new Aqua::ToolItem(QIcon::fromTheme(QStringLiteral("document-open")), QStringLiteral("Open")));
    tb->addStretch();
    auto *search = new Aqua::SearchField;
    search->setPlaceholder(QStringLiteral("Search"));
    tb->addWidget(new Aqua::ToolItem(search, QStringLiteral("Search")));
    w.titleBar()->setToolbarVisible(true);

    auto *split = new QSplitter;
    auto *side = new Aqua::SourceList;
    auto *g = side->addGroup(QStringLiteral("Devices"));
    side->addItem(g, QIcon::fromTheme(QStringLiteral("drive-harddisk")), QStringLiteral("Macintosh HD"));
    auto *g2 = side->addGroup(QStringLiteral("Places"));
    auto *sel = side->addItem(g2, QIcon::fromTheme(QStringLiteral("user-desktop")), QStringLiteral("Desktop"));
    side->addItem(g2, QIcon::fromTheme(QStringLiteral("folder")), QStringLiteral("Applications"))->setData(QStringLiteral("12"), Aqua::SourceList::BadgeRole);
    side->setCurrentIndex(sel->index());
    split->addWidget(side);

    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    auto *row = new QHBoxLayout;
    auto *def = new QPushButton(QStringLiteral("OK"));
    def->setDefault(true);
    row->addWidget(new QPushButton(QStringLiteral("Cancel")));
    row->addWidget(def);
    auto *combo = new QComboBox;
    combo->addItems({QStringLiteral("Helvetica"), QStringLiteral("Lucida Grande")});
    row->addWidget(combo);
    auto *ec = new QComboBox;
    ec->setEditable(true);
    ec->addItems({QStringLiteral("12"), QStringLiteral("14")});
    row->addWidget(ec);
    row->addStretch();
    v->addLayout(row);
    auto *row2 = new QHBoxLayout;
    auto *cb = new QCheckBox(QStringLiteral("Checked"));
    cb->setChecked(true);
    row2->addWidget(cb);
    row2->addWidget(new QCheckBox(QStringLiteral("Unchecked")));
    auto *rb = new QRadioButton(QStringLiteral("Radio"));
    rb->setChecked(true);
    row2->addWidget(rb);
    row2->addWidget(new QRadioButton(QStringLiteral("Other")));
    auto *sp = new QSpinBox;
    sp->setValue(12);
    row2->addWidget(sp);
    row2->addWidget(new QLineEdit(QStringLiteral("Text field")));
    v->addLayout(row2);
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setValue(40);
    v->addWidget(slider);
    auto *pb = new QProgressBar;
    pb->setValue(60);
    pb->setTextVisible(false);
    v->addWidget(pb);
    auto *busy = new QProgressBar;
    busy->setRange(0, 0);
    busy->setTextVisible(false);
    v->addWidget(busy);
    auto *tabs = new QTabWidget;
    auto *table = new QTableWidget(20, 3);
    table->setHorizontalHeaderLabels({QStringLiteral("Name"), QStringLiteral("Date Modified"), QStringLiteral("Size")});
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSortingEnabled(true);
    for (int i = 0; i < 20; ++i)
        table->setItem(i, 0, new QTableWidgetItem(QStringLiteral("Item %1").arg(i)));
    table->selectRow(2);
    tabs->addTab(table, QStringLiteral("General"));
    tabs->addTab(new QWidget, QStringLiteral("Advanced"));
    tabs->addTab(new QWidget, QStringLiteral("Fonts"));
    v->addWidget(tabs, 1);
    auto *grp = new QGroupBox(QStringLiteral("Group"));
    auto *gl = new QHBoxLayout(grp);
    gl->addWidget(new QCheckBox(QStringLiteral("Inside a box")));
    v->addWidget(grp);
    split->addWidget(body);
    split->setSizes({170, 600});
    w.setCentralWidget(split);
    auto *bb = w.bottomBar();
    bb->setText(QStringLiteral("3 items, 12 GB available"));
    w.restoreFrame(QStringLiteral("g"), QSize(820, 600));
    w.show();
    if (argc > 1)
        QTimer::singleShot(1200, [&] {
            w.grab().save(QString::fromLocal8Bit(argv[1]));
            app.quit();
        });
    return app.exec();
}
