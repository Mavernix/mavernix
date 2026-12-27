#include "Panels.h"
#include "Ruler.h"
#include "TextEdit.h"

#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFontDialog>
#include <QFontInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QVBoxLayout>

using namespace Aqua;

static QLabel *smallLabel(const QString &text)
{
    auto *l = new QLabel(text);
    l->setFont(Theme::font(11));
    return l;
}

FontPanel *FontPanel::instance()
{
    static FontPanel *p = new FontPanel;
    return p;
}

static QListWidget *column()
{
    auto *l = new QListWidget;
    l->setFont(Theme::font(11));
    l->setUniformItemSizes(true);
    l->setFrameShape(QFrame::StyledPanel);
    l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    l->setTextElideMode(Qt::ElideRight);
    return l;
}

FontPanel::FontPanel()
    : Panel(nullptr, true)
{
    setTitle(tr("Fonts"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 6, 8, 8);
    v->setSpacing(6);
    m_preview = new QLabel;
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumHeight(46);
    m_preview->setAutoFillBackground(true);
    QPalette pal = m_preview->palette();
    pal.setColor(QPalette::Window, Qt::white);
    pal.setColor(QPalette::WindowText, Qt::black);
    m_preview->setPalette(pal);
    m_preview->setFrameShape(QFrame::StyledPanel);
    v->addWidget(m_preview);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(2);
    grid->addWidget(smallLabel(tr("Collection")), 0, 0);
    grid->addWidget(smallLabel(tr("Family")), 0, 1);
    grid->addWidget(smallLabel(tr("Typeface")), 0, 2);
    grid->addWidget(smallLabel(tr("Size")), 0, 3);
    m_collections = column();
    m_families = column();
    m_faces = column();
    m_sizes = column();
    m_sizeField = new QLineEdit;
    m_sizeField->setFont(Theme::font(11));
    m_sizeSlider = new QSlider(Qt::Vertical);
    m_sizeSlider->setRange(6, 144);
    auto *sizeCol = new QVBoxLayout;
    sizeCol->setSpacing(4);
    sizeCol->addWidget(m_sizeField);
    auto *sizeRow = new QHBoxLayout;
    sizeRow->setSpacing(2);
    sizeRow->addWidget(m_sizes, 1);
    sizeRow->addWidget(m_sizeSlider);
    sizeCol->addLayout(sizeRow, 1);
    grid->addWidget(m_collections, 1, 0);
    grid->addWidget(m_families, 1, 1);
    grid->addWidget(m_faces, 1, 2);
    grid->addLayout(sizeCol, 1, 3);
    grid->setColumnStretch(0, 3);
    grid->setColumnStretch(1, 4);
    grid->setColumnStretch(2, 3);
    grid->setColumnStretch(3, 2);
    v->addLayout(grid, 1);

    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(-1);
    auto *plus = new GradientButton(GradientButton::plus());
    auto *gear = new GradientButton(GradientButton::gear());
    gear->setFixedWidth(34);
    bottom->addWidget(plus);
    bottom->addWidget(gear);
    bottom->addStretch();
    m_search = new SearchField;
    m_search->setPlaceholder(tr("Search"));
    m_search->setFixedWidth(150);
    bottom->addWidget(m_search);
    v->addLayout(bottom);
    setCentralWidget(body);

    m_collections->addItems({tr("All Fonts"), tr("Favorites"), tr("Recently Used"), tr("Fixed Width"), tr("Serif"), tr("Sans Serif")});
    for (int s : {9, 10, 11, 12, 13, 14, 18, 24, 36, 48, 64, 72, 96, 144, 288})
        m_sizes->addItem(QString::number(s));
    m_collections->setCurrentRow(0);
    connect(m_collections, &QListWidget::currentRowChanged, this, [this] { fillFamilies(); });
    connect(m_families, &QListWidget::currentRowChanged, this, [this] {
        fillTypefaces();
        apply();
    });
    connect(m_faces, &QListWidget::currentRowChanged, this, [this] { apply(); });
    connect(m_sizes, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && !m_syncing) {
            m_sizeField->setText(m_sizes->item(row)->text());
            apply();
        }
    });
    connect(m_sizeField, &QLineEdit::editingFinished, this, [this] { apply(); });
    connect(m_sizeSlider, &QSlider::valueChanged, this, [this](int v) {
        if (m_syncing)
            return;
        m_sizeField->setText(QString::number(v));
        apply();
    });
    connect(m_search, &SearchField::textChanged, this, [this] { fillFamilies(); });
    connect(plus, &GradientButton::clicked, this, [this] {
        if (!m_families->currentItem())
            return;
        QSettings s;
        QStringList fav = s.value(QStringLiteral("FontFavorites")).toStringList();
        fav.removeAll(m_families->currentItem()->text());
        fav.prepend(m_families->currentItem()->text());
        s.setValue(QStringLiteral("FontFavorites"), fav);
    });
    fillFamilies();
    resize(560, 360);
}

void FontPanel::fillFamilies()
{
    const QString cur = m_families->currentItem() ? m_families->currentItem()->text() : QString();
    QSignalBlocker b(m_families);
    m_families->clear();
    QStringList fams;
    const int coll = m_collections->currentRow();
    const QStringList all = QFontDatabase::families();
    const QSettings s;
    if (coll == 1)
        fams = s.value(QStringLiteral("FontFavorites")).toStringList();
    else if (coll == 2)
        fams = s.value(QStringLiteral("FontRecent")).toStringList();
    else
        for (const QString &f : all) {
            if (QFontDatabase::isPrivateFamily(f))
                continue;
            if (coll == 3 && !QFontDatabase::isFixedPitch(f))
                continue;
            if (coll == 4 || coll == 5) {
                const bool serif = f.contains(QLatin1String("Serif"), Qt::CaseInsensitive) && !f.contains(QLatin1String("Sans"), Qt::CaseInsensitive);
                const bool knownSerif = QStringList{QStringLiteral("Times"), QStringLiteral("Georgia"), QStringLiteral("Palatino"),
                                                    QStringLiteral("Baskerville"), QStringLiteral("Garamond"), QStringLiteral("Charter"),
                                                    QStringLiteral("Caladea"), QStringLiteral("Cambria")}
                                            .contains(f.section(QLatin1Char(' '), 0, 0));
                if ((coll == 4) != (serif || knownSerif))
                    continue;
            }
            fams << f;
        }
    const QString q = m_search->text();
    for (const QString &f : fams)
        if (q.isEmpty() || f.contains(q, Qt::CaseInsensitive))
            m_families->addItem(f);
    const auto found = m_families->findItems(cur, Qt::MatchExactly);
    if (!found.isEmpty())
        m_families->setCurrentItem(found.first());
}

void FontPanel::fillTypefaces()
{
    const QString cur = m_faces->currentItem() ? m_faces->currentItem()->text() : QString();
    QSignalBlocker b(m_faces);
    m_faces->clear();
    if (!m_families->currentItem())
        return;
    const QStringList styles = QFontDatabase::styles(m_families->currentItem()->text());
    m_faces->addItems(styles);
    const auto found = m_faces->findItems(cur, Qt::MatchExactly);
    m_faces->setCurrentRow(found.isEmpty() ? 0 : m_faces->row(found.first()));
}

void FontPanel::syncFrom(QTextEdit *editor)
{
    if (!editor)
        return;
    m_syncing = true;
    const QTextCharFormat f = editor->currentCharFormat();
    QFont font = f.font();
    const QStringList fams = f.fontFamilies().toStringList();
    QString family = fams.isEmpty() ? editor->document()->defaultFont().family() : fams.first();
    if (!QFontDatabase::families().contains(family))
        family = QFontInfo(QFont(family)).family();
    const qreal size = f.fontPointSize() > 0 ? f.fontPointSize() : editor->document()->defaultFont().pointSizeF();
    auto found = m_families->findItems(family, Qt::MatchExactly);
    if (found.isEmpty()) {
        m_collections->setCurrentRow(0);
        fillFamilies();
        found = m_families->findItems(family, Qt::MatchExactly);
    }
    {
        QSignalBlocker b(m_families);
        if (!found.isEmpty())
            m_families->setCurrentItem(found.first());
    }
    fillTypefaces();
    const QString style = f.fontWeight() >= QFont::DemiBold ? (f.fontItalic() ? QStringLiteral("Bold Italic") : QStringLiteral("Bold"))
                                                            : (f.fontItalic() ? QStringLiteral("Italic") : QString());
    {
        QSignalBlocker b(m_faces);
        for (int i = 0; i < m_faces->count(); ++i) {
            const QString t = m_faces->item(i)->text();
            if ((style.isEmpty() && (t == QLatin1String("Regular") || t == QLatin1String("Roman") || t == QLatin1String("Book") || t == QLatin1String("Medium"))) ||
                t == style || (style == QLatin1String("Italic") && t == QLatin1String("Oblique"))) {
                m_faces->setCurrentRow(i);
                break;
            }
        }
    }
    m_sizeField->setText(QString::number(size));
    m_sizeSlider->setValue(qRound(size));
    {
        QSignalBlocker b(m_sizes);
        const auto s = m_sizes->findItems(QString::number(qRound(size)), Qt::MatchExactly);
        m_sizes->setCurrentItem(s.isEmpty() ? nullptr : s.first());
    }
    QFont pf(family);
    pf.setPointSizeF(qMin<qreal>(size, 24));
    pf.setBold(f.fontWeight() >= QFont::DemiBold);
    pf.setItalic(f.fontItalic());
    m_preview->setFont(pf);
    const QString face = m_faces->currentItem() ? m_faces->currentItem()->text() : QString();
    m_preview->setText((face.isEmpty() ? family : family + QLatin1Char(' ') + face) + QStringLiteral(" – ") + QString::number(size));
    m_syncing = false;
}

void FontPanel::apply()
{
    if (m_syncing || !m_families->currentItem())
        return;
    DocWindow *w = DocWindow::active();
    if (!w || !w->view()->isRich())
        return;
    const QString family = m_families->currentItem()->text();
    const QString face = m_faces->currentItem() ? m_faces->currentItem()->text() : QString();
    const qreal size = m_sizeField->text().toDouble();
    QTextCharFormat f;
    f.setFontFamilies({family});
    if (!face.isEmpty()) {
        const QFont styled = QFontDatabase::font(family, face, 12);
        f.setFontWeight(styled.weight());
        f.setFontItalic(styled.italic());
    }
    if (size > 0)
        f.setFontPointSize(size);
    w->view()->mergeCurrentCharFormat(f);
    QSettings s;
    QStringList recent = s.value(QStringLiteral("FontRecent")).toStringList();
    recent.removeAll(family);
    recent.prepend(family);
    while (recent.size() > 12)
        recent.removeLast();
    s.setValue(QStringLiteral("FontRecent"), recent);
    syncFrom(w->view());
}

FindPanel *FindPanel::instance()
{
    static FindPanel *p = new FindPanel;
    return p;
}

FindPanel::FindPanel()
{
    setTitle(tr("Find"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(18, 14, 18, 14);
    v->setSpacing(8);
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);
    m_find = new QLineEdit;
    m_replace = new QLineEdit;
    m_find->setMinimumWidth(320);
    m_replace->setMinimumWidth(320);
    form->addRow(tr("Find:"), m_find);
    form->addRow(tr("Replace with:"), m_replace);
    v->addLayout(form);
    auto *opts = new QGridLayout;
    opts->setHorizontalSpacing(10);
    opts->addWidget(smallLabel(tr("Replace All Scope:")), 0, 0, Qt::AlignRight);
    auto *entire = new QRadioButton(tr("Entire File"));
    m_selectionOnly = new QCheckBox(tr("Selection"));
    entire->setChecked(true);
    entire->setFont(Theme::font(11));
    m_selectionOnly->setFont(Theme::font(11));
    connect(m_selectionOnly, &QCheckBox::toggled, entire, [entire](bool on) { entire->setChecked(!on); });
    connect(entire, &QRadioButton::toggled, m_selectionOnly, [this](bool on) { m_selectionOnly->setChecked(!on); });
    opts->addWidget(entire, 0, 1);
    opts->addWidget(m_selectionOnly, 0, 2);
    opts->addWidget(smallLabel(tr("Find Options:")), 1, 0, Qt::AlignRight);
    m_mode = new PopUp(this, PopUp::Small);
    m_mode->setItems({tr("Contains"), tr("Starts with"), tr("Full word")});
    opts->addWidget(m_mode, 1, 1);
    m_ignoreCase = new QCheckBox(tr("Ignore Case"));
    m_wrap = new QCheckBox(tr("Wrap Around"));
    m_ignoreCase->setChecked(true);
    m_wrap->setChecked(true);
    m_ignoreCase->setFont(Theme::font(11));
    m_wrap->setFont(Theme::font(11));
    opts->addWidget(m_ignoreCase, 1, 2);
    opts->addWidget(m_wrap, 1, 3);
    v->addLayout(opts);
    auto *buttons = new QHBoxLayout;
    auto *replaceAll = new QPushButton(tr("Replace All"));
    auto *replace = new QPushButton(tr("Replace"));
    auto *replaceFind = new QPushButton(tr("Replace && Find"));
    auto *prev = new QPushButton(tr("Previous"));
    auto *next = new QPushButton(tr("Next"));
    next->setDefault(true);
    buttons->addWidget(replaceAll);
    buttons->addWidget(replace);
    buttons->addWidget(replaceFind);
    buttons->addStretch();
    buttons->addWidget(prev);
    buttons->addWidget(next);
    v->addLayout(buttons);
    m_status = smallLabel(QString());
    v->addWidget(m_status);
    setCentralWidget(body);
    resize(560, 230);

    connect(next, &QPushButton::clicked, this, [this] { findNext(false); });
    connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(false); });
    connect(prev, &QPushButton::clicked, this, [this] { findNext(true); });
    auto replaceOne = [this] {
        DocWindow *w = DocWindow::active();
        if (!w)
            return;
        QTextCursor c = w->view()->textCursor();
        if (c.hasSelection() && c.selectedText().compare(m_find->text(), m_ignoreCase->isChecked() ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0)
            c.insertText(m_replace->text());
    };
    connect(replace, &QPushButton::clicked, this, replaceOne);
    connect(replaceFind, &QPushButton::clicked, this, [this, replaceOne] {
        replaceOne();
        findNext(false);
    });
    connect(replaceAll, &QPushButton::clicked, this, [this] {
        DocWindow *w = DocWindow::active();
        if (!w || m_find->text().isEmpty())
            return;
        QTextEdit *e = w->view();
        QTextDocument *doc = e->document();
        QTextCursor scope = e->textCursor();
        const bool inSel = m_selectionOnly->isChecked() && scope.hasSelection();
        const int start = inSel ? scope.selectionStart() : 0;
        int end = inSel ? scope.selectionEnd() : doc->characterCount();
        QTextDocument::FindFlags flags;
        if (!m_ignoreCase->isChecked())
            flags |= QTextDocument::FindCaseSensitively;
        if (m_mode->currentIndex() == 2)
            flags |= QTextDocument::FindWholeWords;
        int count = 0;
        QTextCursor c(doc);
        c.setPosition(start);
        QTextCursor edit(doc);
        edit.beginEditBlock();
        while (true) {
            c = doc->find(m_find->text(), c, flags);
            if (c.isNull() || c.selectionEnd() > end)
                break;
            const int before = c.selectionEnd() - c.selectionStart();
            c.insertText(m_replace->text());
            end += m_replace->text().size() - before;
            ++count;
        }
        edit.endEditBlock();
        m_status->setText(count ? tr("%n replaced", nullptr, count) : tr("Not found"));
        if (!count)
            QApplication::beep();
    });
}

void FindPanel::showPanel()
{
    show();
    raise();
    activateWindow();
    m_find->setFocus();
    m_find->selectAll();
}

void FindPanel::useSelection()
{
    if (DocWindow *w = DocWindow::active())
        m_find->setText(w->view()->textCursor().selectedText());
}

bool FindPanel::findIn(QTextEdit *e, bool backwards, bool wrap)
{
    QTextDocument::FindFlags flags;
    if (backwards)
        flags |= QTextDocument::FindBackward;
    if (!m_ignoreCase->isChecked())
        flags |= QTextDocument::FindCaseSensitively;
    if (m_mode->currentIndex() == 2)
        flags |= QTextDocument::FindWholeWords;
    const QString needle = m_find->text();
    QTextCursor c = e->document()->find(needle, e->textCursor(), flags);
    if (c.isNull() && wrap) {
        QTextCursor from(e->document());
        if (backwards)
            from.movePosition(QTextCursor::End);
        c = e->document()->find(needle, from, flags);
    }
    if (m_mode->currentIndex() == 1) {
        int guard = 0;
        while (!c.isNull() && c.selectionStart() > 0 && guard++ < 10000) {
            const QChar before = e->document()->characterAt(c.selectionStart() - 1);
            if (!before.isLetterOrNumber())
                break;
            c = e->document()->find(needle, c, flags);
        }
    }
    if (c.isNull())
        return false;
    e->setTextCursor(c);
    e->ensureCursorVisible();
    return true;
}

void FindPanel::findNext(bool backwards)
{
    DocWindow *w = DocWindow::active();
    if (!w || m_find->text().isEmpty()) {
        if (!w)
            return;
        showPanel();
        return;
    }
    const bool ok = findIn(w->view(), backwards, m_wrap->isChecked());
    m_status->setText(ok ? QString() : tr("Not found"));
    if (!ok)
        QApplication::beep();
}

SpacingPanel::SpacingPanel(QTextEdit *editor)
    : Panel(editor->window())
    , m_editor(editor)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setTitle(tr("Spacing"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(20, 14, 20, 14);
    auto *form = new QFormLayout;
    const QTextBlockFormat bf = editor->textCursor().blockFormat();
    m_multiple = new QDoubleSpinBox;
    m_multiple->setRange(0.5, 10);
    m_multiple->setSingleStep(0.1);
    m_multiple->setDecimals(1);
    m_multiple->setValue(bf.lineHeightType() == QTextBlockFormat::ProportionalHeight ? bf.lineHeight() / 100.0 : 1.0);
    m_before = new QDoubleSpinBox;
    m_after = new QDoubleSpinBox;
    for (QDoubleSpinBox *s : {m_before, m_after}) {
        s->setRange(0, 288);
        s->setDecimals(1);
        s->setSuffix(tr(" points"));
    }
    m_before->setValue(bf.topMargin() / Ruler::pxPerPt());
    m_after->setValue(bf.bottomMargin() / Ruler::pxPerPt());
    form->addRow(tr("Line height multiple:"), m_multiple);
    form->addRow(tr("Paragraph spacing before:"), m_before);
    form->addRow(tr("Paragraph spacing after:"), m_after);
    v->addLayout(form);
    auto *row = new QHBoxLayout;
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *ok = new QPushButton(tr("OK"));
    ok->setDefault(true);
    row->addStretch();
    row->addWidget(cancel);
    row->addWidget(ok);
    v->addLayout(row);
    setCentralWidget(body);
    resize(380, 200);
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
    connect(ok, &QPushButton::clicked, this, [this] {
        if (m_editor) {
            QTextBlockFormat f;
            f.setLineHeight(m_multiple->value() * 100, QTextBlockFormat::ProportionalHeight);
            f.setTopMargin(m_before->value() * Ruler::pxPerPt());
            f.setBottomMargin(m_after->value() * Ruler::pxPerPt());
            m_editor->textCursor().mergeBlockFormat(f);
        }
        close();
    });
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
    setTitle(tr("Preferences"));
    Prefs &p = Prefs::get();
    auto *tabs = new QTabWidget;

    auto *nd = new QWidget;
    auto *nv = new QVBoxLayout(nd);
    nv->setContentsMargins(24, 12, 24, 12);
    nv->setSpacing(6);
    auto heading = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setFont(Theme::font(13, true));
        return l;
    };
    nv->addWidget(heading(tr("Format")));
    auto *rich = new QRadioButton(tr("Rich text"));
    auto *plain = new QRadioButton(tr("Plain text"));
    (p.richText ? rich : plain)->setChecked(true);
    auto *wrap = new QCheckBox(tr("Wrap to page"));
    wrap->setChecked(p.wrapToPage);
    auto *fmtRow = new QHBoxLayout;
    fmtRow->addSpacing(18);
    auto *fmtCol = new QVBoxLayout;
    fmtCol->addWidget(rich);
    fmtCol->addWidget(plain);
    fmtRow->addLayout(fmtCol);
    fmtRow->addSpacing(30);
    fmtRow->addWidget(wrap, 0, Qt::AlignTop);
    fmtRow->addStretch();
    nv->addLayout(fmtRow);
    nv->addWidget(heading(tr("Window Size")));
    auto *sizeRow = new QHBoxLayout;
    sizeRow->addSpacing(18);
    auto *wSpin = new QSpinBox;
    wSpin->setRange(20, 400);
    wSpin->setValue(p.widthChars);
    auto *hSpin = new QSpinBox;
    hSpin->setRange(5, 200);
    hSpin->setValue(p.heightLines);
    sizeRow->addWidget(new QLabel(tr("Width:")));
    sizeRow->addWidget(wSpin);
    sizeRow->addWidget(smallLabel(tr("characters")));
    sizeRow->addSpacing(20);
    sizeRow->addWidget(new QLabel(tr("Height:")));
    sizeRow->addWidget(hSpin);
    sizeRow->addWidget(smallLabel(tr("lines")));
    sizeRow->addStretch();
    nv->addLayout(sizeRow);
    nv->addWidget(heading(tr("Font")));
    auto fontRow = [&](const QString &label, QString *family, qreal *size) {
        auto *row = new QHBoxLayout;
        row->addSpacing(18);
        auto *name = new QLabel(label);
        name->setMinimumWidth(110);
        row->addWidget(name);
        auto *shown = new QLabel(QStringLiteral("%1 %2").arg(*family).arg(*size));
        shown->setMinimumWidth(180);
        row->addWidget(shown, 1);
        auto *change = new QPushButton(tr("Change…"));
        row->addWidget(change);
        connect(change, &QPushButton::clicked, this, [this, family, size, shown] {
            bool ok = false;
            QFont f(*family);
            f.setPointSizeF(*size);
            const QFont chosen = QFontDialog::getFont(&ok, f, this, tr("Fonts"));
            if (ok) {
                *family = chosen.family();
                *size = chosen.pointSizeF();
                shown->setText(QStringLiteral("%1 %2").arg(*family).arg(*size));
                Prefs::get().save();
            }
        });
        nv->addLayout(row);
    };
    fontRow(tr("Plain text font:"), &p.plainFamily, &p.plainSize);
    fontRow(tr("Rich text font:"), &p.richFamily, &p.richSize);
    nv->addWidget(heading(tr("Properties")));
    auto *props = new QFormLayout;
    props->setContentsMargins(18, 0, 0, 0);
    auto *author = new QLineEdit(p.author);
    auto *company = new QLineEdit(p.company);
    auto *copyright = new QLineEdit(p.copyright);
    props->addRow(tr("Author:"), author);
    props->addRow(tr("Organization:"), company);
    props->addRow(tr("Copyright:"), copyright);
    nv->addLayout(props);
    nv->addWidget(heading(tr("Options")));
    auto *ruler = new QCheckBox(tr("Show ruler"));
    ruler->setChecked(p.showRuler);
    auto *quotes = new QCheckBox(tr("Smart quotes"));
    quotes->setChecked(p.smartQuotes);
    auto *dashes = new QCheckBox(tr("Smart dashes"));
    dashes->setChecked(p.smartDashes);
    auto *optGrid = new QGridLayout;
    optGrid->setContentsMargins(18, 0, 0, 0);
    optGrid->addWidget(ruler, 0, 0);
    optGrid->addWidget(quotes, 0, 1);
    optGrid->addWidget(dashes, 1, 1);
    nv->addLayout(optGrid);
    nv->addStretch();
    auto *restore = new QPushButton(tr("Restore All Defaults"));
    nv->addWidget(restore, 0, Qt::AlignHCenter);
    tabs->addTab(nd, tr("New Document"));

    auto *os = new QWidget;
    auto *ov = new QVBoxLayout(os);
    ov->setContentsMargins(24, 12, 24, 12);
    ov->addWidget(heading(tr("When Opening a File:")));
    auto *ignore = new QCheckBox(tr("Ignore rich text commands in HTML and RTF files"));
    ignore->setChecked(p.ignoreRichCommands);
    ov->addWidget(ignore);
    ov->addWidget(heading(tr("When Saving a File:")));
    auto *addTxt = new QCheckBox(tr("Add \".txt\" extension to plain text files"));
    addTxt->setChecked(p.addTxtExtension);
    ov->addWidget(addTxt);
    ov->addWidget(heading(tr("Plain Text File Encoding")));
    auto *encForm = new QFormLayout;
    auto *openEnc = new PopUp;
    openEnc->setItems({tr("Automatic"), tr("Unicode (UTF-8)"), tr("Western (Windows Latin 1)")});
    auto *saveEnc = new PopUp;
    saveEnc->setItems({tr("Unicode (UTF-8)")});
    encForm->addRow(tr("Opening files:"), openEnc);
    encForm->addRow(tr("Saving files:"), saveEnc);
    ov->addLayout(encForm);
    ov->addStretch();
    tabs->addTab(os, tr("Open and Save"));

    setCentralWidget(tabs);
    resize(520, 600);

    auto commit = [=] {
        Prefs &q = Prefs::get();
        q.richText = rich->isChecked();
        q.wrapToPage = wrap->isChecked();
        q.widthChars = wSpin->value();
        q.heightLines = hSpin->value();
        q.author = author->text();
        q.company = company->text();
        q.copyright = copyright->text();
        q.showRuler = ruler->isChecked();
        q.smartQuotes = quotes->isChecked();
        q.smartDashes = dashes->isChecked();
        q.ignoreRichCommands = ignore->isChecked();
        q.addTxtExtension = addTxt->isChecked();
        q.save();
    };
    for (QAbstractButton *b : std::initializer_list<QAbstractButton *>{rich, plain, wrap, ruler, quotes, dashes, ignore, addTxt})
        connect(b, &QAbstractButton::toggled, this, commit);
    connect(wSpin, &QSpinBox::valueChanged, this, commit);
    connect(hSpin, &QSpinBox::valueChanged, this, commit);
    for (QLineEdit *e : {author, company, copyright})
        connect(e, &QLineEdit::editingFinished, this, commit);
    connect(restore, &QPushButton::clicked, this, [this] {
        QSettings s;
        for (const QString &g : {QStringLiteral("NewDoc"), QStringLiteral("Fonts"), QStringLiteral("Options"), QStringLiteral("Open"),
                                 QStringLiteral("Save")})
            s.remove(g);
        Prefs::get().load();
        close();
        showPrefs();
    });
}
