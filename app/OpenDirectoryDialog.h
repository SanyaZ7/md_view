#ifndef OPENDIRECTORYDIALOG_H
#define OPENDIRECTORYDIALOG_H

#include <QDialog>
#include <QHash>
#include <QStringList>

#include "DirectoryTreeWidget.h"

class QCheckBox;

namespace Ui {
class OpenDirectoryDialog;
}

/*
 * Диалог «Файл → Открыть каталог…»: выбор корневого каталога,
 * типов файлов и стиля отображения. Файлы не открываются.
 *
 * Список категорий можно сузить фильтром по расширениям, введённым
 * через запятую (например «dvg,dxf,svg»). Фильтр хранится на уровне
 * приложения и сохраняется между открытиями диалога и сменой каталога.
 */
class OpenDirectoryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OpenDirectoryDialog(QWidget *parent = nullptr);
    ~OpenDirectoryDialog() override;

    // Устанавливает каталог и сразу сканирует его (например, при
    // перетаскивании каталога в приложение).
    void setDirectory(const QString &path);

    QString selectedDirectory() const;
    QStringList selectedExtensions() const;
    QStringList selectedDateExtensions() const;
    bool showFolders() const;
    bool showFolderDate() const;
    DirectoryTreeWidget::Style selectedStyle() const;

private slots:
    void browse();
    void scanPath(const QString &path);
    void applyExtensionFilter();

private:
    Ui::OpenDirectoryDialog *ui;

    // Категории в порядке отображения: расширения, затем файлы без расширения.
    QStringList m_extensionKeys;
    QStringList m_extensionLabels;
    // Количество файлов, найденных для каждой категории (по m_extensionKeys).
    QHash<QString, int> m_extensionCounts;
    // Полный набор категорий и счётчиков до применения фильтра по вводам.
    QStringList m_allKeys;
    QStringList m_allLabels;
    QHash<QString, int> m_allCounts;
    // Полный набор категорий для пересчёта статистики папок.
    QStringList m_allCategories;
    // Статистика по вложенным папкам последнего сканирования.
    DirectoryTreeWidget::FolderStats m_folderStats;

    QCheckBox *checkBoxAt(int row, int column) const;
    void updateDateAvailability(int row);
    void updateFolderCount();
    void fillTable(const QStringList &keys, const QStringList &labels,
                   const QHash<QString, int> &counts);

    // Фильтр расширений, общий для всех экземпляров диалога
    // (сбрасывается только при завершении приложения).
    static QStringList s_extensionFilter;
};

#endif // OPENDIRECTORYDIALOG_H