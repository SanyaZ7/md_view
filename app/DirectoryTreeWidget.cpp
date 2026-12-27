#include "DirectoryTreeWidget.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QVector>

const QString DirectoryTreeWidget::NoExtText = QStringLiteral("\x01<no-ext:text>");
const QString DirectoryTreeWidget::NoExtBinary = QStringLiteral("\x01<no-ext:binary>");

namespace {

const int MaxSniffBytes = 8192;
const int BinaryNonPrintablePercent = 30;

struct Node
{
    QString name;
    QDateTime mtime;
    bool isDir = false;
    QVector<Node> children; // только для каталогов
    bool hasMatch = false;  // в поддереве есть подходящий файл
};

// Категория файла по имени: расширение в нижнем регистре.
// Файлы без расширения требуют чтения содержимого.
QString categoryOfName(const QString &name)
{
    const int dot = name.lastIndexOf('.');
    if (dot <= 0) {
        return QString();
    }

    return name.mid(dot + 1).toLower();
}

QString categoryOf(const QFileInfo &info)
{
    const QString suffix = categoryOfName(info.fileName());
    if (!suffix.isEmpty()) {
        return suffix;
    }

    return DirectoryTreeWidget::looksBinaryFile(info.absoluteFilePath())
               ? DirectoryTreeWidget::NoExtBinary
               : DirectoryTreeWidget::NoExtText;
}

// Рекурсивно строит дерево каталогов. Скрытые каталоги (VCS и подобные)
// пропускаются целиком, символические ссылки не обходятся.
// Файлы всегда идут раньше папок.
Node buildNode(const QString &path, const QStringList &extensions)
{
    Node node;
    const QFileInfo info(path);
    node.name = info.fileName();
    node.mtime = info.lastModified();
    node.isDir = true;

    const QFileInfoList entries = QDir(path).entryInfoList(
        QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs | QDir::NoSymLinks, QDir::Name);

    for (const QFileInfo &entry : entries) {
        if (entry.isDir() && entry.fileName().startsWith('.')) {
            continue;
        }

        Node child;
        child.name = entry.fileName();
        child.mtime = entry.lastModified();
        child.isDir = entry.isDir();

        if (child.isDir) {
            child = buildNode(entry.absoluteFilePath(), extensions);
        } else {
            child.hasMatch = extensions.contains(categoryOf(entry));
        }

        if (child.isDir && child.hasMatch) {
            node.hasMatch = true;
        } else if (!child.isDir && child.hasMatch) {
            node.hasMatch = true;
        }

        node.children.append(child);
    }

    return node;
}

bool isShown(const Node &node, bool showFolders)
{
    if (!node.isDir) {
        return node.hasMatch;
    }

    return node.hasMatch || showFolders;
}

QString formatDate(const QDateTime &mtime)
{
    return mtime.isValid() ? mtime.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString();
}

struct Line
{
    QString text; // отступ + имя (или путь)
    QString date;
};

// Ширина строки с учётом раскрытия табов до ближайшей позиции кратной 8.
int displayWidth(const QString &text)
{
    int width = 0;
    for (const QChar &ch : text) {
        if (ch == QLatin1Char('\t')) {
            width = (width / 8 + 1) * 8;
        } else {
            ++width;
        }
    }
    return width;
}

// Превращает набор строк в текст с выравниванием даты в общей колонке.
QString renderLines(const QVector<Line> &lines)
{
    int width = 0;
    for (const Line &line : lines) {
        width = qMax(width, displayWidth(line.text));
    }

    QString text;
    for (const Line &line : lines) {
        if (line.date.isEmpty()) {
            text += line.text + '\n';
        } else {
            text += line.text + QString(width + 2 - displayWidth(line.text), ' ') + line.date + '\n';
        }
    }

    return text;
}

void appendFlat(const Node &node, const QString &dirPath, QStringList *paths)
{
    for (const Node &child : node.children) {
        if (child.isDir) {
            appendFlat(child, dirPath + '/' + child.name, paths);
        } else if (child.hasMatch) {
            paths->append(dirPath + '/' + child.name);
        }
    }
}

// Стиль «Дерево с треугольниками». Файлы первыми, затем папки.
void appendTree(const Node &node, int depth, const QStringList &dateExtensions, bool showFolders,
                bool showFolderDate, QVector<Line> *out)
{
    // Отступ — таб: вывод может отправляться в LLM, где табы дешевле пробелов.
    const QString indent(depth, QLatin1Char('\t'));

    for (const Node &child : node.children) {
        if (!child.isDir) {
            if (!child.hasMatch) {
                continue;
            }

            Line line;
            line.text = indent + child.name;

            const QString suffix = categoryOfName(child.name);
            if (!suffix.isEmpty() && dateExtensions.contains(suffix)) {
                line.date = formatDate(child.mtime);
            }

            out->append(line);
            continue;
        }

        if (!isShown(child, showFolders)) {
            continue;
        }

        Line line;
        line.text = indent + QStringLiteral("▼ ") + child.name;
        if (showFolderDate) {
            line.date = formatDate(child.mtime);
        }
        out->append(line);

        appendTree(child, depth + 1, dateExtensions, showFolders, showFolderDate, out);
    }
}

// Стиль «Вывод утилиты tree». Файлы первыми, затем папки.
void appendTreeOutput(const Node &node, const QString &prefix, const QStringList &dateExtensions,
                      bool showFolders, bool showFolderDate, QVector<Line> *out)
{
    QVector<const Node *> ordered;
    ordered.reserve(node.children.size());

    for (const Node &child : node.children) {
        if (!child.isDir) {
            ordered.append(&child);
        }
    }
    for (const Node &child : node.children) {
        if (child.isDir) {
            ordered.append(&child);
        }
    }

    for (int i = 0; i < ordered.size(); ++i) {
        const Node &child = *ordered[i];
        const bool last = (i == ordered.size() - 1);

        // Пропущенные узлы не должны влиять на выбор «последнего» отрисованного.
        bool visible = child.isDir ? isShown(child, showFolders) : child.hasMatch;
        if (!visible) {
            continue;
        }

        // «Последним» считается последний видимый в своей группе.
        bool lastVisible = last;
        if (!last) {
            for (int j = i + 1; j < ordered.size(); ++j) {
                const Node &next = *ordered[j];
                if (next.isDir ? isShown(next, showFolders) : next.hasMatch) {
                    lastVisible = false;
                    break;
                }
            }
        }

        const QString branch = lastVisible ? QStringLiteral("└── ") : QStringLiteral("├── ");

        Line line;

        if (child.isDir) {
            line.text = prefix + branch + child.name;
            if (showFolderDate) {
                line.date = formatDate(child.mtime);
            }
            out->append(line);

            // Продолжение строки — табы вместо пробелов (см. appendTree).
            appendTreeOutput(child, prefix + (lastVisible ? QStringLiteral("\t")
                                                          : QStringLiteral("│\t")),
                             dateExtensions, showFolders, showFolderDate, out);
        } else {
            line.text = prefix + branch + child.name;

            const QString suffix = categoryOfName(child.name);
            if (!suffix.isEmpty() && dateExtensions.contains(suffix)) {
                line.date = formatDate(child.mtime);
            }
            out->append(line);
        }
    }
}

} // namespace

QString DirectoryTreeWidget::buildText(const QString &rootPath, const QStringList &extensions,
                                const QStringList &dateExtensions, bool showFolders,
                                bool showFolderDate, Style style)
{
    const QFileInfo rootInfo(rootPath);
    if (!rootInfo.exists()) {
        return QObject::tr("Каталог не найден: %1").arg(rootPath);
    }

    const Node root = buildNode(rootPath, extensions);

    QVector<Line> lines;

    if (style == Style::Flat) {
        QStringList paths;
        appendFlat(root, rootInfo.absoluteFilePath(), &paths);
        paths.sort(Qt::CaseInsensitive);

        for (const QString &path : paths) {
            const QFileInfo info(path);

            Line line;
            line.text = path;

            const QString category = categoryOf(info);
            if (dateExtensions.contains(category)) {
                line.date = formatDate(info.lastModified());
            }

            lines.append(line);
        }

        return renderLines(lines);
    }

    Line rootLine;
    rootLine.text = rootInfo.absoluteFilePath();
    if (style == Style::Tree) {
        rootLine.text.prepend(QStringLiteral("▼ "));
    }
    if (showFolderDate) {
        rootLine.date = formatDate(root.mtime);
    }
    lines.append(rootLine);

    if (style == Style::Tree) {
        appendTree(root, 1, dateExtensions, showFolders, showFolderDate, &lines);
    } else {
        appendTreeOutput(root, QString(), dateExtensions, showFolders, showFolderDate, &lines);
    }

    return renderLines(lines);
}

namespace {

// Рекурсивный обход для countFolders(). Возвращает, есть ли в поддереве
// каталога path подходящий файл; счётчики FolderStats обновляются по месту.
bool countFoldersWalk(const QString &path, const QStringList &extensions,
                      DirectoryTreeWidget::FolderStats *stats)
{
    bool hasMatch = false;

    const QFileInfoList entries = QDir(path).entryInfoList(
        QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs | QDir::NoSymLinks, QDir::Name);

    for (const QFileInfo &entry : entries) {
        if (entry.isDir()) {
            if (entry.fileName().startsWith('.')) {
                continue;
            }
            ++stats->total;
            if (countFoldersWalk(entry.absoluteFilePath(), extensions, stats)) {
                ++stats->nonEmpty;
                hasMatch = true;
            }
        } else if (extensions.contains(categoryOf(entry))) {
            hasMatch = true;
        }
    }

    return hasMatch;
}

} // namespace

DirectoryTreeWidget::FolderStats DirectoryTreeWidget::countFolders(const QString &rootPath,
                                                                   const QStringList &extensions)
{
    // Корневой каталог в счётчики не попадает: считаются только вложенные.
    FolderStats stats;
    countFoldersWalk(rootPath, extensions, &stats);
    return stats;
}

bool DirectoryTreeWidget::looksBinaryFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    const QByteArray head = file.read(MaxSniffBytes);
    file.close();

    if (head.contains('\0')) {
        return true;
    }

    if (head.isEmpty()) {
        return false;
    }

    int nonPrintable = 0;
    for (char raw : head) {
        const unsigned char ch = static_cast<unsigned char>(raw);
        if (ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v' || ch == 0x1B ||
            (ch >= 0x20 && ch < 0x7F) || ch >= 0x80) {
            continue;
        }
        ++nonPrintable;
    }

    return nonPrintable * 100 > head.size() * BinaryNonPrintablePercent;
}
