// Reading a theme's window frame the way the compositor does
// (src/compositor/decoration/theme-file.cpp): the themes that come with the
// desktop are valid, and a mistake in a theme is refused with its place named.

#include <QtTest>

#include <stdexcept>

#include "theme-file.hpp"

class TestThemeFile : public QObject
{
    Q_OBJECT

  private:
    // A copy of the plain theme with `change` applied to its text, in a
    // folder of its own.
    static QString changed_plain_theme(QTemporaryDir& folder, const QString& from, const QString& to)
    {
        QFile original(QStringLiteral(THEMES_DIR "/plain/theme.toml"));
        if (!original.open(QIODevice::ReadOnly))
        {
            qFatal("cannot read the plain theme");
        }
        QString text = QString::fromUtf8(original.readAll());
        if (!text.contains(from))
        {
            qFatal("the plain theme has no \"%s\" to change", qPrintable(from));
        }
        text.replace(from, to);

        QFile changed(folder.filePath(QStringLiteral("theme.toml")));
        if (!changed.open(QIODevice::WriteOnly))
        {
            qFatal("cannot write the changed theme");
        }
        changed.write(text.toUtf8());
        return folder.path();
    }

  private slots:
    void the_shipped_themes_are_valid_data()
    {
        QTest::addColumn<QString>("theme");
        QTest::newRow("plain") << QStringLiteral("plain");
    }

    void the_shipped_themes_are_valid()
    {
        QFETCH(QString, theme);
        const themed::window_theme_t read =
            themed::load_window_theme((QStringLiteral(THEMES_DIR "/") + theme).toStdString());
        QVERIFY(read.titlebar_height > 0);
        QVERIFY(read.button_width > 0);
        QVERIFY(!read.close.looks.empty());
    }

    void a_misspelt_key_is_refused_by_name()
    {
        QTemporaryDir folder;
        const QString theme = changed_plain_theme(folder, QStringLiteral("[window.buttons.close]\n"),
            QStringLiteral("[window.buttons.close]\nnormall = { color = \"#000000\" }\n"));
        try
        {
            themed::load_window_theme(theme.toStdString());
            QFAIL("a theme with an unknown key was accepted");
        }
        catch (const std::exception& error)
        {
            QVERIFY2(QString::fromUtf8(error.what()).contains(QStringLiteral("normall")), error.what());
        }
    }

    void a_style_changes_only_what_it_names()
    {
        QTemporaryDir folder;
        const QString theme = changed_plain_theme(folder, QStringLiteral("[window.buttons.close]\n"),
            QStringLiteral("[window.styles.metal.titlebar]\nheight = 77\nbackground = { color = \"#112233\" }\n\n"
                           "[window.buttons.close]\n"));
        const auto ordinary = themed::load_window_theme(theme.toStdString());
        const auto metal = themed::load_window_theme(theme.toStdString(), "metal");
        const auto unknown = themed::load_window_theme(theme.toStdString(), "wood");
        QVERIFY(ordinary.titlebar_height != 77);
        QCOMPARE(metal.titlebar_height, 77);
        QCOMPARE(metal.titlebar_background_joined.color.red, metal.titlebar_background.color.red);
        QCOMPARE(metal.button_width, ordinary.button_width);
        QCOMPARE(unknown.titlebar_height, ordinary.titlebar_height);
    }

    void a_misspelt_key_of_a_style_is_refused()
    {
        QTemporaryDir folder;
        const QString theme = changed_plain_theme(folder, QStringLiteral("[window.buttons.close]\n"),
            QStringLiteral("[window.styles.metal.titlebar]\nheigth = 77\n\n[window.buttons.close]\n"));
        QVERIFY_THROWS_EXCEPTION(std::exception, themed::load_window_theme(theme.toStdString(), "metal"));
    }

    void a_tool_bar_is_known_by_its_first_row()
    {
        const auto plain = themed::load_window_theme(THEMES_DIR "/plain");
        QVERIFY(plain.tool_bar_top.has_value());
        QCOMPARE(qRound(plain.tool_bar_top->color.red * 255), 0xe4);
        QCOMPARE(qRound(plain.tool_bar_top->color_inactive.red * 255), 0xe4);

        QTemporaryDir folder;
        const auto lined =
            themed::load_window_theme(changed_plain_theme(folder, QStringLiteral("fill = [\"#e4e4e4\"]\n"),
                QStringLiteral("fill = [\"#e4e4e4\"]\ntop_line = \"#102030\"\nfill_inactive = [\"#d0d0d0\"]\n"))
                    .toStdString());
        QCOMPARE(qRound(lined.tool_bar_top->color.blue * 255), 0x30);
        QCOMPARE(qRound(lined.tool_bar_top->color_inactive.red * 255), 0xd0);
    }

    void a_tool_bar_in_the_windows_colour_is_not_looked_for()
    {
        QTemporaryDir folder;
        const QString theme = changed_plain_theme(
            folder, QStringLiteral("fill = [\"#e4e4e4\"]\n"), QStringLiteral("fill = [\"#efefef\"]\n"));
        QVERIFY(!themed::load_window_theme(theme.toStdString()).tool_bar_top.has_value());
    }

    void a_missing_theme_is_refused()
    {
        QVERIFY_THROWS_EXCEPTION(std::exception, themed::load_window_theme("/nonexistent"));
    }
};

QTEST_APPLESS_MAIN(TestThemeFile)
#include "test-theme-file.moc"
