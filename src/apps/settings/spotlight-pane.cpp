#include "spotlight-pane.hpp"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

namespace {
const struct { const char* id; const char* label; } kCategories[] = {
    {"applications", "Applications"},
    {"preferences", "System Preferences"},
    {"folders", "Folders"},
    {"documents", "Documents"},
    {"images", "Images"},
    {"music", "Music"},
    {"movies", "Movies"},
};
} // namespace

SearchPane::SearchPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    auto* tabs = new QTabWidget(this);

    auto* results = new QWidget;
    auto* rl = new QVBoxLayout(results);
    rl->setSpacing(8);
    rl->addWidget(new QLabel(QStringLiteral("Only selected categories appear in Search search results:")));

    QStringList enabled = choices.value(QStringLiteral("search"), QStringLiteral("categories")).toStringList();
    const bool allByDefault = enabled.isEmpty();

    loading = true;
    for (const auto& c : kCategories)
    {
        auto* box = new QCheckBox(QString::fromUtf8(c.label));
        box->setProperty("cat_id", QString::fromLatin1(c.id));
        box->setChecked(allByDefault || enabled.contains(QLatin1String(c.id)));
        connect(box, &QCheckBox::toggled, this, [this](bool) {
            if (!loading)
                saveCategories();
        });
        cat_boxes.append(box);
        rl->addWidget(box);
    }
    rl->addStretch();
    tabs->addTab(results, QStringLiteral("Search Results"));

    auto* privacy = new QWidget;
    auto* pl = new QVBoxLayout(privacy);
    pl->setSpacing(8);
    pl->addWidget(new QLabel(QStringLiteral("Prevent Search from searching these locations:")));

    exclude_list = new QListWidget;
    const QStringList excluded = choices.value(QStringLiteral("search"), QStringLiteral("exclude")).toStringList();
    exclude_list->addItems(excluded);
    pl->addWidget(exclude_list, 1);

    auto* add_btn = new QPushButton(QStringLiteral("+"));
    add_btn->setFixedWidth(30);
    auto* rem_btn = new QPushButton(QStringLiteral("−"));
    rem_btn->setFixedWidth(30);
    connect(add_btn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Exclude Folder"), QDir::homePath());
        if (dir.isEmpty())
            return;
        if (exclude_list->findItems(dir, Qt::MatchExactly).isEmpty())
        {
            exclude_list->addItem(dir);
            saveExcludes();
        }
    });
    connect(rem_btn, &QPushButton::clicked, this, [this]() {
        delete exclude_list->takeItem(exclude_list->currentRow());
        saveExcludes();
    });

    auto* btns = new QHBoxLayout;
    btns->setSpacing(4);
    btns->addWidget(add_btn);
    btns->addWidget(rem_btn);
    btns->addStretch();
    pl->addLayout(btns);
    tabs->addTab(privacy, QStringLiteral("Privacy"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(tabs);
    loading = false;
}

void SearchPane::saveCategories()
{
    QStringList out;
    for (const QCheckBox* b : cat_boxes)
        if (b->isChecked())
            out << b->property("cat_id").toString();
    choices.set(QStringLiteral("search"), QStringLiteral("categories"), out);
}

void SearchPane::saveExcludes()
{
    QStringList out;
    for (int i = 0; i < exclude_list->count(); ++i)
        out << exclude_list->item(i)->text();
    choices.set(QStringLiteral("search"), QStringLiteral("exclude"), out);
}
