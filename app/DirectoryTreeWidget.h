#ifndef DIRECTORYTREEWIDGET_H
#define DIRECTORYTREEWIDGET_H

#include <QString>
#include <QStringList>

/*
 * Read-only представление структуры каталога.
 * Файлы не открываются: виджет только строит текст в одном из трёх стилей.
 */

class DirectoryTreeWidget
{
public:
    enum class Style {
        Flat,       // плоский список полных путей
        Tree,       // дерево с треугольниками
        TreeOutput  // вывод утилиты tree (├──, └──, │)
    };

    // Специальные маркеры категорий файлов без расширения.
    static const QString NoExtText;
    static const QString NoExtBinary;

    // Количество вложенных папок (корневая не учитывается).
    struct FolderStats {
        int total = 0;    // все вложенные папки, включая пустые
        int nonEmpty = 0; // папки, в поддереве которых есть файл из extensions
    };

    // Считает вложенные папки каталога. Скрытые папки не учитываются,
    // символические ссылки не обходятся.
    static FolderStats countFolders(const QString &rootPath, const QStringList &extensions);

    /*
     * Строит текст структуры каталога в одном из трёх стилей.
     * extensions — список категорий: реальные расширения ("cpp") и маркеры
     * NoExtText / NoExtBinary.
     * dateExtensions — подмножество extensions, для которых показывать дату.
     * showFolders — показывать также пустые папки и папки без подходящих файлов.
     * showFolderDate — показывать дату для папок.
     */
    static QString buildText(const QString &rootPath,
                             const QStringList &extensions,
                             const QStringList &dateExtensions,
                             bool showFolders,
                             bool showFolderDate,
                             Style style);

    // Определяет, является ли файл бинарным (по первым байтам содержимого).
    static bool looksBinaryFile(const QString &filePath);
};

#endif // DIRECTORYTREEWIDGET_H
