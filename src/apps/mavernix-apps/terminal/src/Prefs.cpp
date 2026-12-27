#include "Prefs.h"
#include "TermView.h"
#include "TermWindow.h"

#include "AquaPaint.h"
#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QDoubleSpinBox>
#include <QFontDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

using namespace Aqua;

namespace Prefs {
bool newTabsSameSettings()
{
    return QSettings().value(QStringLiteral("Startup/NewTabsSameSettings"), false).toBool();
}
bool newTabsSameDirectory()
{
    return QSettings().value(QStringLiteral("Startup/NewTabsSameDirectory"), true).toBool();
}
int promptOnClose()
{
    return QSettings().value(QStringLiteral("Startup/PromptOnClose"), 2).toInt();
}
}

ColorWell::ColorWell(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(44, 23);
    setCursor(Qt::PointingHandCursor);
}

void ColorWell::setColor(const QColor &c)
{
    m_color = c;
    update();
}

void ColorWell::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    Paint::vgradient(p, r, QColor(250, 250, 250), QColor(214, 214, 214));
    p.setPen(QColor(120, 120, 120));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r);
    const QRectF inner = r.adjusted(5, 5, -5, -5);
    p.fillRect(inner, m_color);
    p.setPen(QColor(80, 80, 80));
    p.drawRect(inner);
}

void ColorWell::mouseReleaseEvent(QMouseEvent *e)
{
    if (!rect().contains(e->position().toPoint()))
        return;
    const QColor c = QColorDialog::getColor(m_color, this, tr("Colors"));
    if (c.isValid()) {
        setColor(c);
        emit colorChanged(c);
    }
}

static QIcon previewTile(const Profile &raw)
{
    const Profile p = raw.resolved();
    QPixmap pm(64, 44);
    pm.fill(Qt::transparent);
    QPainter g(&pm);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(QColor(110, 110, 110));
    g.setBrush(p.background);
    g.drawRect(QRectF(0.5, 0.5, 63, 43));
    QFont f = p.font();
    f.setPixelSize(10);
    g.setFont(f);
    g.setPen(p.text);
    g.drawText(QRectF(4, 3, 58, 12), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("$ ls"));
    g.setPen(p.ansi[4].lightness() < 60 && p.background.lightness() < 60 ? p.ansi[12] : p.ansi[4]);
    g.drawText(QRectF(4, 15, 58, 12), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Desktop"));
    g.setPen(p.text);
    g.drawText(QRectF(4, 27, 58, 12), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("$"));
    g.fillRect(QRectF(13, 29, 6, 10), p.cursor);
    return QIcon(pm);
}

void PrefsWindow::showPrefs()
{
    static QPointer<PrefsWindow> w;
    if (!w)
        w = new PrefsWindow;
    w->show();
    w->raise();
    w->activateWindow();
}

PrefsWindow::PrefsWindow()
{
    setAttribute(Qt::WA_DeleteOnClose);
    setTitle(tr("Settings"));
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    const struct {
        const char *label;
        QStringList icons;
    } items[] = {
        {"Startup", {QStringLiteral("utilities-terminal"), QStringLiteral("terminal")}},
        {"Settings", {QStringLiteral("preferences-system"), QStringLiteral("preferences-desktop")}},
        {"Window Groups", {QStringLiteral("window-duplicate"), QStringLiteral("view-grid")}},
        {"Encodings", {QStringLiteral("preferences-desktop-locale"), QStringLiteral("format-text-direction-ltr")}},
    };
    tl->addStretch();
    int i = 0;
    for (const auto &it : items) {
        QIcon icon;
        for (const QString &n : it.icons)
            if (icon.isNull())
                icon = QIcon::fromTheme(n);
        auto *ti = new ToolItem(icon, tr(it.label));
        ti->setCheckable(true);
        connect(ti, &ToolItem::clicked, this, [this, i] { selectPane(i); });
        tl->addWidget(ti);
        m_items << ti;
        ++i;
    }
    tl->addStretch();
    titleBar()->setToolbarVisible(true);

    m_panes = new QStackedWidget;
    m_panes->addWidget(startupPane());
    m_panes->addWidget(settingsPane());
    m_panes->addWidget(groupsPane());
    m_panes->addWidget(encodingsPane());
    setCentralWidget(m_panes);
    resize(760, 560);
    selectPane(1);
}

void PrefsWindow::selectPane(int i)
{
    m_panes->setCurrentIndex(i);
    for (int k = 0; k < m_items.size(); ++k)
        m_items[k]->setChecked(k == i);
    static const char *titles[] = {"Startup", "Settings", "Window Groups", "Encodings"};
    setTitle(tr(titles[i]));
}

QWidget *PrefsWindow::startupPane()
{
    auto *w = new QWidget;
    auto *f = new QFormLayout(w);
    f->setContentsMargins(40, 24, 40, 24);
    f->setVerticalSpacing(12);
    f->setLabelAlignment(Qt::AlignRight);
    auto *startup = new PopUp;
    startup->setItems(Profiles::instance().names());
    startup->setCurrentIndex(startup->findText(Profiles::instance().startupName()));
    connect(startup, &PopUp::activated, this, [startup] { Profiles::instance().setStartupName(startup->currentText()); });
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("New window with settings:")));
    row->addWidget(startup);
    row->addStretch();
    f->addRow(tr("On startup, open:"), row);

    auto *sameSettings = new PopUp;
    sameSettings->setItems({tr("Default Settings"), tr("Same Settings")});
    sameSettings->setCurrentIndex(Prefs::newTabsSameSettings() ? 1 : 0);
    connect(sameSettings, &PopUp::activated, this,
            [sameSettings] { QSettings().setValue(QStringLiteral("Startup/NewTabsSameSettings"), sameSettings->currentIndex() == 1); });
    f->addRow(tr("New tabs open with:"), sameSettings);
    auto *sameDir = new QCheckBox(tr("Open new tabs in the same folder"));
    sameDir->setChecked(Prefs::newTabsSameDirectory());
    connect(sameDir, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("Startup/NewTabsSameDirectory"), on); });
    f->addRow(QString(), sameDir);

    auto *shellBox = new QVBoxLayout;
    auto *login = new QRadioButton(tr("Default login shell"));
    auto *custom = new QRadioButton(tr("Command (complete path):"));
    auto *cmd = new QLineEdit(QSettings().value(QStringLiteral("Startup/ShellCommand"), QStringLiteral("/bin/bash")).toString());
    const bool useCustom = QSettings().value(QStringLiteral("Startup/UseShellCommand"), false).toBool();
    (useCustom ? custom : login)->setChecked(true);
    cmd->setEnabled(useCustom);
    shellBox->addWidget(login);
    auto *crow = new QHBoxLayout;
    crow->addWidget(custom);
    crow->addWidget(cmd, 1);
    shellBox->addLayout(crow);
    connect(custom, &QRadioButton::toggled, cmd, &QWidget::setEnabled);
    connect(custom, &QRadioButton::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("Startup/UseShellCommand"), on); });
    connect(cmd, &QLineEdit::editingFinished, this, [cmd] { QSettings().setValue(QStringLiteral("Startup/ShellCommand"), cmd->text()); });
    f->addRow(tr("Shells open with:"), shellBox);

    auto *prompt = new PopUp;
    prompt->setItems({tr("Always"), tr("Never"), tr("Only if there are processes other than the login shell")});
    prompt->setCurrentIndex(Prefs::promptOnClose());
    connect(prompt, &PopUp::activated, this, [prompt] { QSettings().setValue(QStringLiteral("Startup/PromptOnClose"), prompt->currentIndex()); });
    f->addRow(tr("Prompt before closing:"), prompt);
    return w;
}

QWidget *PrefsWindow::groupsPane()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(24, 24, 24, 24);
    auto *l = new QLabel(tr("Window groups save the arrangement of your Terminal windows and tabs.\n"
                            "Use Window > Save Windows as Group… to create one."));
    l->setWordWrap(true);
    l->setAlignment(Qt::AlignCenter);
    v->addStretch();
    v->addWidget(l);
    v->addStretch();
    return w;
}

QWidget *PrefsWindow::encodingsPane()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(24, 16, 24, 16);
    v->addWidget(new QLabel(tr("Encodings:")));
    auto *list = new QListWidget;
    for (const char *e : {"Unicode (UTF-8)", "Western (ISO Latin 1)", "Western (Windows Latin 1)", "Japanese (EUC)", "Japanese (Shift JIS)",
                          "Chinese (GB 18030)", "Korean (EUC)", "Cyrillic (KOI8-R)", "Central European (ISO Latin 2)"}) {
        auto *it = new QListWidgetItem(QString::fromLatin1(e), list);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(QString::fromLatin1(e).startsWith(QLatin1String("Unicode")) ? Qt::Checked : Qt::Unchecked);
    }
    v->addWidget(list, 1);
    return w;
}

QWidget *PrefsWindow::settingsPane()
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(16, 14, 16, 14);
    h->setSpacing(12);

    auto *left = new QVBoxLayout;
    left->setSpacing(-1);
    m_list = new QListWidget;
    m_list->setIconSize(QSize(64, 44));
    m_list->setFixedWidth(200);
    m_list->setSpacing(2);
    left->addWidget(m_list, 1);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(-1);
    auto *plus = new GradientButton(GradientButton::plus());
    auto *minus = new GradientButton(GradientButton::minus());
    auto *gear = new GradientButton(GradientButton::gear());
    gear->setFixedWidth(34);
    auto *def = new QPushButton(tr("Default"));
    def->setFont(Theme::font(11));
    buttons->addWidget(plus);
    buttons->addWidget(minus);
    buttons->addWidget(gear);
    buttons->addStretch();
    buttons->addWidget(def);
    left->addLayout(buttons);
    h->addLayout(left);

    auto *tabs = new QTabWidget;
    h->addWidget(tabs, 1);

    auto *text = new QWidget;
    auto *tv = new QVBoxLayout(text);
    tv->setContentsMargins(16, 12, 16, 12);
    auto *fontRow = new QHBoxLayout;
    fontRow->addWidget(new QLabel(tr("Font:")));
    auto *fontName = new QLabel;
    fontName->setFrameShape(QFrame::StyledPanel);
    fontName->setMinimumWidth(220);
    fontRow->addWidget(fontName, 1);
    auto *fontChange = new QPushButton(tr("Change…"));
    fontRow->addWidget(fontChange);
    tv->addLayout(fontRow);
    auto *aa = new QCheckBox(tr("Antialias text"));
    auto *boldF = new QCheckBox(tr("Use bold fonts"));
    auto *bright = new QCheckBox(tr("Use bright colors for bold text"));
    auto *blink = new QCheckBox(tr("Blink cursor"));
    for (QCheckBox *c : {aa, boldF, bright})
        tv->addWidget(c);
    auto *curRow = new QHBoxLayout;
    curRow->addWidget(new QLabel(tr("Cursor:")));
    auto *block = new QRadioButton(tr("Block"));
    auto *under = new QRadioButton(tr("Underline"));
    auto *barC = new QRadioButton(tr("Vertical Bar"));
    auto *shapeGroup = new QButtonGroup(this);
    shapeGroup->addButton(block, 0);
    shapeGroup->addButton(under, 1);
    shapeGroup->addButton(barC, 2);
    curRow->addWidget(block);
    curRow->addWidget(under);
    curRow->addWidget(barC);
    curRow->addStretch();
    curRow->addWidget(blink);
    tv->addLayout(curRow);
    auto *colors = new QGridLayout;
    colors->setHorizontalSpacing(8);
    auto *wText = new ColorWell, *wBold = new ColorWell, *wSel = new ColorWell, *wCursor = new ColorWell, *wBg = new ColorWell;
    colors->addWidget(new QLabel(tr("Text")), 0, 0, Qt::AlignRight);
    colors->addWidget(wText, 0, 1);
    colors->addWidget(new QLabel(tr("Bold Text")), 0, 2, Qt::AlignRight);
    colors->addWidget(wBold, 0, 3);
    colors->addWidget(new QLabel(tr("Selection")), 1, 0, Qt::AlignRight);
    colors->addWidget(wSel, 1, 1);
    colors->addWidget(new QLabel(tr("Cursor")), 1, 2, Qt::AlignRight);
    colors->addWidget(wCursor, 1, 3);
    colors->setColumnStretch(4, 1);
    tv->addLayout(colors);
    auto *ansiBox = new QGroupBox(tr("ANSI Colors"));
    auto *ag = new QGridLayout(ansiBox);
    static const char *names[] = {"Black", "Red", "Green", "Yellow", "Blue", "Magenta", "Cyan", "White"};
    QList<ColorWell *> ansi;
    ag->addWidget(new QLabel(tr("Normal")), 0, 1, Qt::AlignCenter);
    ag->addWidget(new QLabel(tr("Bright")), 0, 2, Qt::AlignCenter);
    ag->addWidget(new QLabel(tr("Normal")), 0, 4, Qt::AlignCenter);
    ag->addWidget(new QLabel(tr("Bright")), 0, 5, Qt::AlignCenter);
    for (int i = 0; i < 16; ++i)
        ansi << new ColorWell;
    for (int i = 0; i < 8; ++i) {
        const int col = i < 4 ? 0 : 3;
        const int row = 1 + i % 4;
        auto *l = new QLabel(tr(names[i]));
        l->setFont(Theme::font(11));
        ag->addWidget(l, row, col, Qt::AlignRight);
        ag->addWidget(ansi[i], row, col + 1);
        ag->addWidget(ansi[i + 8], row, col + 2);
    }
    tv->addWidget(ansiBox);
    tv->addStretch();
    tabs->addTab(text, tr("Text"));

    auto *win = new QWidget;
    auto *wv = new QVBoxLayout(win);
    wv->setContentsMargins(16, 12, 16, 12);
    auto *titleBox = new QGroupBox(tr("Title"));
    auto *tg = new QGridLayout(titleBox);
    auto *custom = new QLineEdit;
    auto *tProc = new QCheckBox(tr("Active process name"));
    auto *tShell = new QCheckBox(tr("Shell command name"));
    auto *tTty = new QCheckBox(tr("TTY name"));
    auto *tSize = new QCheckBox(tr("Dimensions"));
    tg->addWidget(custom, 0, 0, 1, 2);
    tg->addWidget(tProc, 1, 0);
    tg->addWidget(tShell, 1, 1);
    tg->addWidget(tTty, 2, 0);
    tg->addWidget(tSize, 2, 1);
    wv->addWidget(titleBox);
    auto *wf = new QFormLayout;
    auto *bgRow = new QHBoxLayout;
    bgRow->addWidget(wBg);
    bgRow->addStretch();
    wf->addRow(tr("Background color:"), bgRow);
    auto *sizeRow = new QHBoxLayout;
    auto *cols = new QSpinBox;
    cols->setRange(10, 500);
    auto *rows = new QSpinBox;
    rows->setRange(2, 300);
    sizeRow->addWidget(cols);
    sizeRow->addWidget(new QLabel(tr("columns")));
    sizeRow->addSpacing(10);
    sizeRow->addWidget(rows);
    sizeRow->addWidget(new QLabel(tr("rows")));
    sizeRow->addStretch();
    wf->addRow(tr("Window Size:"), sizeRow);
    auto *sbRow = new QHBoxLayout;
    auto *sbLimit = new QCheckBox(tr("Limit number of rows to:"));
    auto *sbRows = new QSpinBox;
    sbRows->setRange(100, 1000000);
    sbRows->setSingleStep(1000);
    sbRow->addWidget(sbLimit);
    sbRow->addWidget(sbRows);
    sbRow->addStretch();
    wf->addRow(tr("Scrollback:"), sbRow);
    wv->addLayout(wf);
    wv->addStretch();
    tabs->addTab(win, tr("Window"));

    auto *sh = new QWidget;
    auto *sf = new QFormLayout(sh);
    sf->setContentsMargins(16, 12, 16, 12);
    auto *runCmd = new QLineEdit;
    runCmd->setPlaceholderText(tr("Run command after the shell starts"));
    sf->addRow(tr("Startup:"), runCmd);
    auto *exit = new PopUp;
    exit->setItems({tr("Close the window"), tr("Close if the shell exited cleanly"), tr("Don't close the window")});
    sf->addRow(tr("When the shell exits:"), exit);
    tabs->addTab(sh, tr("Shell"));

    auto *adv = new QWidget;
    auto *af = new QFormLayout(adv);
    af->setContentsMargins(16, 12, 16, 12);
    auto *term = new PopUp;
    term->setItems({QStringLiteral("xterm-256color"), QStringLiteral("xterm-color"), QStringLiteral("xterm"), QStringLiteral("vt100"),
                    QStringLiteral("vt102"), QStringLiteral("ansi")});
    af->addRow(tr("Declare terminal as:"), term);
    auto *meta = new QCheckBox(tr("Use option (Alt) as meta key"));
    af->addRow(tr("Input:"), meta);
    auto *audible = new QCheckBox(tr("Audible bell"));
    auto *visual = new QCheckBox(tr("Visual bell"));
    auto *bells = new QVBoxLayout;
    bells->addWidget(audible);
    bells->addWidget(visual);
    af->addRow(tr("Bell:"), bells);
    tabs->addTab(adv, tr("Advanced"));

    auto changed = [this] {
        if (!m_loading)
            store();
    };
    m_fill = [=] {
        m_loading = true;
        const Profile &p = m_edit;
        fontName->setText(QStringLiteral("%1 %2 pt.").arg(p.fontFamily).arg(p.fontPointSize));
        aa->setChecked(p.antialias);
        boldF->setChecked(p.boldFonts);
        bright->setChecked(p.brightBold);
        blink->setChecked(p.blinkCursor);
        shapeGroup->button(int(p.cursorShape))->setChecked(true);
        wText->setColor(p.text);
        wBold->setColor(p.boldText);
        wSel->setColor(p.selection);
        wCursor->setColor(p.cursor);
        wBg->setColor(p.background);
        for (int i = 0; i < 16; ++i)
            ansi[i]->setColor(p.ansi[i]);
        custom->setText(p.customTitle);
        tProc->setChecked(p.titleProcess);
        tShell->setChecked(p.titleShell);
        tTty->setChecked(p.titleTty);
        tSize->setChecked(p.titleSize);
        cols->setValue(p.columns);
        rows->setValue(p.rows);
        sbLimit->setChecked(p.scrollback > 0);
        sbRows->setValue(p.scrollback > 0 ? p.scrollback : 10000);
        sbRows->setEnabled(p.scrollback > 0);
        runCmd->setText(p.command);
        exit->setCurrentIndex(int(p.onExit));
        term->setCurrentIndex(qMax(0, term->findText(p.termType)));
        meta->setChecked(p.optionAsMeta);
        audible->setChecked(p.audibleBell);
        visual->setChecked(p.visualBell);
        m_loading = false;
    };
    auto bindCheck = [&](QCheckBox *c, bool Profile::*field) {
        connect(c, &QCheckBox::toggled, this, [this, field, changed](bool on) {
            if (m_loading)
                return;
            m_edit.*field = on;
            changed();
        });
    };
    bindCheck(aa, &Profile::antialias);
    bindCheck(boldF, &Profile::boldFonts);
    bindCheck(bright, &Profile::brightBold);
    bindCheck(blink, &Profile::blinkCursor);
    bindCheck(tProc, &Profile::titleProcess);
    bindCheck(tShell, &Profile::titleShell);
    bindCheck(tTty, &Profile::titleTty);
    bindCheck(tSize, &Profile::titleSize);
    bindCheck(meta, &Profile::optionAsMeta);
    bindCheck(audible, &Profile::audibleBell);
    bindCheck(visual, &Profile::visualBell);
    auto bindColor = [&](ColorWell *w, QColor Profile::*field) {
        connect(w, &ColorWell::colorChanged, this, [this, field, changed](const QColor &c) {
            m_edit.*field = c;
            changed();
        });
    };
    bindColor(wText, &Profile::text);
    bindColor(wBold, &Profile::boldText);
    bindColor(wSel, &Profile::selection);
    bindColor(wCursor, &Profile::cursor);
    bindColor(wBg, &Profile::background);
    for (int i = 0; i < 16; ++i)
        connect(ansi[i], &ColorWell::colorChanged, this, [this, i, changed](const QColor &c) {
            m_edit.ansi[i] = c;
            changed();
        });
    connect(shapeGroup, &QButtonGroup::idClicked, this, [this, changed](int id) {
        m_edit.cursorShape = Profile::CursorShape(id);
        changed();
    });
    connect(fontChange, &QPushButton::clicked, this, [this, fontName, changed] {
        bool ok = false;
        QFont cur(m_edit.fontFamily);
        cur.setPointSizeF(m_edit.fontPointSize);
        const QFont f = QFontDialog::getFont(&ok, cur, this, tr("Fonts"), QFontDialog::MonospacedFonts);
        if (!ok)
            return;
        m_edit.fontFamily = f.family();
        m_edit.fontPointSize = f.pointSizeF();
        fontName->setText(QStringLiteral("%1 %2 pt.").arg(m_edit.fontFamily).arg(m_edit.fontPointSize));
        changed();
    });
    connect(custom, &QLineEdit::editingFinished, this, [this, custom, changed] {
        m_edit.customTitle = custom->text();
        changed();
    });
    connect(cols, &QSpinBox::valueChanged, this, [this, changed](int v) {
        m_edit.columns = v;
        changed();
    });
    connect(rows, &QSpinBox::valueChanged, this, [this, changed](int v) {
        m_edit.rows = v;
        changed();
    });
    connect(sbLimit, &QCheckBox::toggled, this, [this, sbRows, changed](bool on) {
        sbRows->setEnabled(on);
        if (m_loading)
            return;
        m_edit.scrollback = on ? sbRows->value() : 0;
        changed();
    });
    connect(sbRows, &QSpinBox::valueChanged, this, [this, sbLimit, changed](int v) {
        if (sbLimit->isChecked())
            m_edit.scrollback = v;
        changed();
    });
    connect(runCmd, &QLineEdit::editingFinished, this, [this, runCmd, changed] {
        m_edit.command = runCmd->text();
        changed();
    });
    connect(exit, &PopUp::activated, this, [this, exit, changed] {
        m_edit.onExit = Profile::ExitAction(exit->currentIndex());
        changed();
    });
    connect(term, &PopUp::activated, this, [this, term, changed] {
        m_edit.termType = term->currentText();
        changed();
    });

    connect(m_list, &QListWidget::currentTextChanged, this, [this](const QString &t) {
        if (!t.isEmpty())
            loadProfile(t.section(QLatin1Char('\n'), 0, 0).remove(QStringLiteral(" (Default)")));
    });
    connect(plus, &GradientButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("New Settings"), tr("Name:"), QLineEdit::Normal, tr("Untitled"), &ok);
        if (!ok || name.trimmed().isEmpty() || Profiles::instance().names().contains(name.trimmed()))
            return;
        Profile p = m_edit;
        p.name = name.trimmed();
        p.builtIn = false;
        Profiles::instance().set(p);
        refreshList();
        loadProfile(p.name);
    });
    connect(minus, &GradientButton::clicked, this, [this] {
        if (m_edit.builtIn)
            return;
        Profiles::instance().remove(m_edit.name);
        refreshList();
    });
    connect(def, &QPushButton::clicked, this, [this] {
        Profiles::instance().setDefaultName(m_edit.name);
        refreshList();
    });
    refreshList();
    return w;
}

void PrefsWindow::refreshList()
{
    const QString cur = m_edit.name.isEmpty() ? Profiles::instance().defaultName() : m_edit.name;
    QSignalBlocker b(m_list);
    m_list->clear();
    const QString def = Profiles::instance().defaultName();
    for (const QString &n : Profiles::instance().names()) {
        auto *it = new QListWidgetItem(previewTile(Profiles::instance().get(n)), n == def ? n + tr(" (Default)") : n, m_list);
        it->setData(Qt::UserRole, n);
        if (n == cur)
            m_list->setCurrentItem(it);
    }
    loadProfile(cur);
}

void PrefsWindow::loadProfile(const QString &name)
{
    m_edit = Profiles::instance().get(name);
    if (m_fill)
        m_fill();
}

void PrefsWindow::store()
{
    Profiles::instance().set(m_edit);
    for (TermWindow *w : TermWindow::all())
        for (TermView *t : w->views())
            if (t->profileName() == m_edit.name)
                t->setProfile(m_edit);
    if (QListWidgetItem *it = m_list->currentItem())
        it->setIcon(previewTile(m_edit));
}
