#pragma once

#include <QFileDialog>
#include <QString>
#include <QStringList>

namespace Aqua {
QString getOpenFileName(QWidget *parent = nullptr, const QString &caption = QString(), const QString &dir = QString(),
                        const QString &filter = QString(), QString *selectedFilter = nullptr,
                        QFileDialog::Options options = QFileDialog::Options());
QStringList getOpenFileNames(QWidget *parent = nullptr, const QString &caption = QString(), const QString &dir = QString(),
                             const QString &filter = QString(), QString *selectedFilter = nullptr,
                             QFileDialog::Options options = QFileDialog::Options());
QString getSaveFileName(QWidget *parent = nullptr, const QString &caption = QString(), const QString &dir = QString(),
                        const QString &filter = QString(), QString *selectedFilter = nullptr,
                        QFileDialog::Options options = QFileDialog::Options());
QString getExistingDirectory(QWidget *parent = nullptr, const QString &caption = QString(), const QString &dir = QString(),
                             QFileDialog::Options options = QFileDialog::ShowDirsOnly);
}
