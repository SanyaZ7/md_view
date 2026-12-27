#include "OpenDirectoryDialog.h"
#include "./ui_OpenDirectoryDialog.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QMessageBox>
#include <QSet>
#include <QTableWidgetItem>

namespace {

const int ColumnType = 0;
const int ColumnCount = 1;
const int ColumnShow = 2;
const int ColumnDate = 3;

// Рекурсивный обход каталога. Скрытые каталоги пропускаются,
// символические ссылки не обходятся. Счётчики собирают количество
// файлов каждой категории.
void collectTypes(const QString &path, QSet<QString> *extensions, QHash<QString, int> *counts,
                  bool *textNoExt, bool *binaryNoExt)
{
    const QFileInfoList entries = QDir(path).entryInfoList(
        QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs | QDir::NoSymLinks, QDir::Name);

    for (const QFileInfo &entry : entries) {
        if (entry.isDir()) {
            if (entry.fileName().startsWith('.')) {
                continue;
            }
            collectTypes(entry.absoluteFilePath(), extensions, counts, textNoExt, binaryNoExt);
            continue;
        }

        const QString suffix = entry.suffix().toLower();
        if (suffix.isEmpty()) {
            if (DirectoryTreeWidget::looksBinaryFile(entry.absoluteFilePath())) {
                *binaryNoExt = true;
                ++(*counts)[DirectoryTreeWidget::NoExtBinary];
            } else {
                *textNoExt = true;
                ++(*counts)[DirectoryTreeWidget::NoExtText];
            }
            continue;
        }

        extensions->insert(suffix);
        ++(*counts)[suffix];
    }
}

// Разбирает строку фильтра: запятая как разделитель, допустимы
// ведущие точки и пробелы, регистр не важен. Пустая строка даёт
// пустой список (= без ограничения).
QStringList parseExtensionFilter(const QString &text)
{
    QStringList result;
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);

    for (const QString &part : parts) {
        QString key = part.trimmed();
        while (key.startsWith(QLatin1Char('.'))) {
            key.remove(0, 1);
        }
        key = key.toLower();

        if (!key.isEmpty() && !result.contains(key)) {
            result.append(key);
        }
    }

    return result;
}

} // namespace

QStringList OpenDirectoryDialog::s_extensionFilter;

OpenDirectoryDialog::OpenDirectoryDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::OpenDirectoryDialog)
{
    ui->setupUi(this);

    ui->tableTypes->horizontalHeader()->setSectionResizeMode(ColumnType, QHeaderView::Stretch);
    ui->tableTypes->horizontalHeader()->setSectionResizeMode(ColumnCount, QHeaderView::ResizeToContents);
    ui->tableTypes->horizontalHeader()->setSectionResizeMode(ColumnShow, QHeaderView::ResizeToContents);
    ui->tableTypes->horizontalHeader()->setSectionResizeMode(ColumnDate, QHeaderView::ResizeToContents);

    ui->editExtFilter->setText(s_extensionFilter.join(QLatin1String(",")));

    connect(ui->btnBrowse, &QPushButton::clicked, this, &OpenDirectoryDialog::browse);
    connect(ui->editPath, &QLineEdit::editingFinished, this, [this]() {
        scanPath(ui->editPath->text().trimmed());
    });
    connect(ui->btnApplyFilter, &QPushButton::clicked, this, &OpenDirectoryDialog::applyExtensionFilter);
    connect(ui->btnOk, &QPushButton::clicked, this, [this]() {
        const QString path = ui->editPath->text().trimmed();
        const QFileInfo info(path);

        if (!info.exists() || !info.isDir()) {
            QMessageBox::warning(this, tr("Открыть каталог"),
                                 tr("Каталог не найден:\n%1").arg(path));
            return;
        }

        if (m_allKeys.isEmpty()) {
            scanPath(path);
        }

        accept();
    });
}

OpenDirectoryDialog::~OpenDirectoryDialog()
{
    delete ui;
}

void OpenDirectoryDialog::setDirectory(const QString &path)
{
    ui->editPath->setText(path);
    scanPath(path);
}

void OpenDirectoryDialog::browse()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Выберите каталог"), ui->editPath->text().trimmed());

    if (path.isEmpty()) {return;}
    ui->editPath->setText(path);
    scanPath(path);
}

QCheckBox *OpenDirectoryDialog::checkBoxAt(int row, int column) const
{
    return qobject_cast<QCheckBox *>(ui->tableTypes->cellWidget(row, column));
}

void OpenDirectoryDialog::updateDateAvailability(int row)
{
    const QCheckBox *show = checkBoxAt(row, ColumnShow);
    QCheckBox *date = checkBoxAt(row, ColumnDate);

    if (date) {
        // Дата папок работает независимо от чекбокса «Показывать»,
        // поэтому у строки «Папки» чекбокс даты всегда активен.
        date->setEnabled(row == m_extensionKeys.size() ||
                         (show && show->isChecked()));
    }
}

void OpenDirectoryDialog::fillTable(const QStringList &keys, const QStringList &labels,
                                    const QHash<QString, int> &counts)
{
    m_extensionKeys = keys;
    m_extensionLabels = labels;
    m_extensionCounts = counts;

    const int extensionRows = keys.size();

    ui->tableTypes->setRowCount(extensionRows + 1);
    ui->tableTypes->setSortingEnabled(false);

    for (int row = 0; row < extensionRows; ++row) {
        auto *name = new QTableWidgetItem(labels.at(row));
        name->setFlags(Qt::ItemIsEnabled);
        ui->tableTypes->setItem(row, ColumnType, name);

        auto *count = new QTableWidgetItem(QString::number(counts.value(keys.at(row), 0)));
        count->setFlags(Qt::ItemIsEnabled);
        count->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        ui->tableTypes->setItem(row, ColumnCount, count);

        auto *show = new QCheckBox();
        show->setChecked(true);
        ui->tableTypes->setCellWidget(row, ColumnShow, show);

        auto *date = new QCheckBox();
        date->setChecked(false);
        ui->tableTypes->setCellWidget(row, ColumnDate, date);

        connect(show, &QCheckBox::toggled, this, [this, row](bool) { updateDateAvailability(row); });
        updateDateAvailability(row);
    }

    // Отдельная строка «Папки».
    const int folderRow = extensionRows;

    auto *folderName = new QTableWidgetItem(tr("Папки"));
    folderName->setFlags(Qt::ItemIsEnabled);
    ui->tableTypes->setItem(folderRow, ColumnType, folderName);

    auto *folderShow = new QCheckBox();
    folderShow->setChecked(false);
    ui->tableTypes->setCellWidget(folderRow, ColumnShow, folderShow);

    auto *folderDate = new QCheckBox();
    folderDate->setChecked(false);
    ui->tableTypes->setCellWidget(folderRow, ColumnDate, folderDate);

    connect(folderShow, &QCheckBox::toggled, this, [this](bool) { updateFolderCount(); });

    updateDateAvailability(folderRow);
    updateFolderCount();
}

void OpenDirectoryDialog::updateFolderCount()
{
    const QCheckBox *show = checkBoxAt(m_extensionKeys.size(), ColumnShow);

    // Без галочки «Показывать» показывается только непустое содержимое,
    // поэтому и счётчик — только непустых папок.
    const int count = (show && show->isChecked()) ? m_folderStats.total : m_folderStats.nonEmpty;

    auto *item = new QTableWidgetItem(QString::number(count));
    item->setFlags(Qt::ItemIsEnabled);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    ui->tableTypes->setItem(m_extensionKeys.size(), ColumnCount, item);
}

void OpenDirectoryDialog::scanPath(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir()) {return;}

    QSet<QString> extensions;
    QHash<QString, int> counts;
    bool textNoExt = false;
    bool binaryNoExt = false;
    collectTypes(path, &extensions, &counts, &textNoExt, &binaryNoExt);

    m_allKeys.clear();
    m_allLabels.clear();
    m_allCounts = counts;
    m_allCategories = extensions.values();
    if (textNoExt) {
        m_allCategories.append(DirectoryTreeWidget::NoExtText);
    }
    if (binaryNoExt) {
        m_allCategories.append(DirectoryTreeWidget::NoExtBinary);
    }

    QStringList sorted = extensions.values();
    sorted.sort(Qt::CaseInsensitive);

    for (const QString &suffix : sorted) {
        m_allKeys.append(suffix);
        m_allLabels.append('.' + suffix);
    }

    // Категории файлов без расширения показываются всегда, если такие
    // файлы найдены, и не скрываются фильтром по расширениям.
    if (textNoExt) {
        m_allKeys.append(DirectoryTreeWidget::NoExtText);
        m_allLabels.append(tr("Без расширения (текст)"));
    }

    if (binaryNoExt) {
        m_allKeys.append(DirectoryTreeWidget::NoExtBinary);
        m_allLabels.append(tr("Без расширения (бинарные)"));
    }

    // Счётчик папок считается по всем найденным категориям, до фильтра.
    m_folderStats = DirectoryTreeWidget::countFolders(path, m_allCategories);

    applyExtensionFilter();

    ui->labelStatus->setText(tr("Каталог: %1 — найдено типов: %2")
                                 .arg(info.absoluteFilePath())
                                 .arg(m_extensionKeys.size()));
}

void OpenDirectoryDialog::applyExtensionFilter()
{
    s_extensionFilter = parseExtensionFilter(ui->editExtFilter->text());

    QStringList keys;
    QStringList labels;
    QHash<QString, int> counts;
    QStringList categories;

    for (int i = 0; i < m_allKeys.size(); ++i) {
        const QString &key = m_allKeys.at(i);

        // Категории без расширения проходят фильтр всегда.
        const bool noExtCategory = key == DirectoryTreeWidget::NoExtText ||
                                   key == DirectoryTreeWidget::NoExtBinary;
        if (!s_extensionFilter.isEmpty() && !noExtCategory &&
            !s_extensionFilter.contains(key)) {
            continue;
        }

        keys.append(key);
        labels.append(m_allLabels.at(i));
        counts.insert(key, m_allCounts.value(key, 0));
        categories.append(key);
    }

    // Пересчитываем статистику папок: «непустой» теперь означает
    // «содержит файл интересующей (отфильтрованной) категории».
    if (!m_allCategories.isEmpty()) {
        m_folderStats = DirectoryTreeWidget::countFolders(ui->editPath->text().trimmed(),
                                                          categories);
    }

    fillTable(keys, labels, counts);
}

QString OpenDirectoryDialog::selectedDirectory() const
{
    return ui->editPath->text().trimmed();
}

QStringList OpenDirectoryDialog::selectedExtensions() const
{
    QStringList result;

    for (int row = 0; row < m_extensionKeys.size(); ++row) {
        const QCheckBox *show = checkBoxAt(row, ColumnShow);
        if (show && show->isChecked()) {
            result.append(m_extensionKeys.at(row));
        }
    }

    return result;
}

QStringList OpenDirectoryDialog::selectedDateExtensions() const
{
    QStringList result;

    for (int row = 0; row < m_extensionKeys.size(); ++row) {
        const QCheckBox *show = checkBoxAt(row, ColumnShow);
        const QCheckBox *date = checkBoxAt(row, ColumnDate);

        if (show && date && show->isChecked() && date->isChecked()) {
            result.append(m_extensionKeys.at(row));
        }
    }

    return result;
}

bool OpenDirectoryDialog::showFolders() const
{
    const QCheckBox *show = checkBoxAt(m_extensionKeys.size(), ColumnShow);
    return show && show->isChecked();
}

bool OpenDirectoryDialog::showFolderDate() const
{
    const QCheckBox *date = checkBoxAt(m_extensionKeys.size(), ColumnDate);
    return date && date->isChecked();
}

DirectoryTreeWidget::Style OpenDirectoryDialog::selectedStyle() const
{
    switch (ui->comboStyle->currentIndex()) {
    case 0: return DirectoryTreeWidget::Style::Flat;
    case 1: return DirectoryTreeWidget::Style::Tree;
    default: return DirectoryTreeWidget::Style::TreeOutput;
    }
}