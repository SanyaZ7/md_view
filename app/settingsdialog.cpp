#include "settingsdialog.h"
#include "MathRenderDialog.h"
#include "./ui_settingsdialog.h"

SettingsDialog::SettingsDialog(const Settings &settings, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::SettingsDialog)
    , m_mathRender(settings.mathRender)
{
    ui->setupUi(this);
    loadFromSettings(settings);

    // Поле количества строк доступно только при включённом ограничении.
    connect(ui->chkLimitCodeBlockHeight, &QCheckBox::toggled,
            this, &SettingsDialog::updateCodeBlockLinesVisibility);
    updateCodeBlockLinesVisibility();

    /* Параметры формул настраиваются в отдельном диалоге (Вид → …). */
    connect(ui->btnMathRender, &QPushButton::clicked, this, [this]() {
        MathRenderDialog dlg(this);
        if (dlg.exec() == QDialog::Accepted) {
            /* Диалог уже применил значения глобально; запоминаем их,
             * чтобы «ОК» в этом диалоге не вернул прежние. */
            m_mathRender = math::renderParams();
        }
    });
}

SettingsDialog::~SettingsDialog()
{
    delete ui;
}

Settings SettingsDialog::settings() const
{
    Settings s;
    saveToSettings(s);
    /* Параметры формул живут в отдельном диалоге: сохраняем те,
     * что действовали, а не значения по умолчанию. */
    s.mathRender = m_mathRender;
    return s;
}

void SettingsDialog::loadFromSettings(const Settings &s)
{
    ui->chkLineNumbers->setChecked(s.lineNumbers);
    ui->chkWordWrap->setChecked(s.wordWrap);
    ui->spinTabStopWidth->setValue(qBound(1, s.tabStopWidth, 16));

    ui->chkLimitCodeBlockHeight->setChecked(s.limitCodeBlockHeight);
    ui->spinCodeBlockMaxLines->setValue(qMax(8, s.codeBlockMaxLines));

    ui->chkDropFilesAsPaths->setChecked(s.dropFilesAsPaths);
}

void SettingsDialog::saveToSettings(Settings &s) const
{
    s.lineNumbers = ui->chkLineNumbers->isChecked();
    s.wordWrap    = ui->chkWordWrap->isChecked();
    s.tabStopWidth = qBound(1, ui->spinTabStopWidth->value(), 16);

    s.limitCodeBlockHeight = ui->chkLimitCodeBlockHeight->isChecked();
    s.codeBlockMaxLines    = qMax(8, ui->spinCodeBlockMaxLines->value());

    s.dropFilesAsPaths   = ui->chkDropFilesAsPaths->isChecked();
}

void SettingsDialog::updateCodeBlockLinesVisibility()
{
    const bool enabled = ui->chkLimitCodeBlockHeight->isChecked();

    ui->labelCodeBlockMaxLines->setVisible(enabled);
    ui->spinCodeBlockMaxLines->setVisible(enabled);
}
