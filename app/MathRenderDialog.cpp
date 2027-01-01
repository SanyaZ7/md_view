#include "MathRenderDialog.h"
#include "./ui_MathRenderDialog.h"

#include <QLocale>
#include <QTextDocument>
#include <QTextEdit>

#include "math_renderer.h"

#include <type_traits>

namespace {

/*
 * Демонстрационная формула для превью: гамильтониан квантовой
 * механики с волновой функцией и энергией.
 *
 * Превью рендерится в display-режиме (render_block_formula), как
 * блочные формулы в документах. Покрытые параметры (проверено
 * фактическим выводом рендерера, а не по догадке):
 *   - \frac{\hbar^2}{2m}  → U+E080…, display-дробь
 *                          (fracBarGap — зазор от черты до числителя
 *                          и знаменателя, регулятор сжатия по высоте);
 *   - \hbar^2, \psi_1     → U+E090…, ScriptObject
 *                          (scriptScale/superScale/subScale, superRise/subDrop,
 *                          scriptGapX);
 *   - \lambda_i^2         → U+E093…U+E095, пара столбиком
 *                          (pairRowGap);
 *   - \hat{H}             → U+E020…, HatObject (hatGap);
 *   - =, +, -             → U+E040…, OperatorObject (operatorAxisShift,
 *                          operatorGap);
 *   - \sum_{i=1}^{N}      → U+E070…, BigOperatorObject: пределы i=1 снизу
 *                          и N сверху, на тех же скриптовых параметрах;
 *   - \sqrt[n]{x}         → U+E010 + U+E096…, SqrtObject с индексом
 *                          (sqrtIndexGap — зазор от низа индекса
 *                          до кромки radical).
 */
const char *kPreviewFormula =
    "\\hat{H} = -\\frac{\\hbar^2}{2m}\\nabla^2 + V(\\mathbf{r}), \\quad "
    "\\Psi = \\begin{pmatrix} \\psi_1 \\\\ \\psi_2 \\end{pmatrix}, \\quad "
    "E_n = \\sum_{i=1}^{N} \\lambda_i^2 |\\psi_i|^2, \\quad "
    "\\sqrt[n]{x^m} = \\sqrt[3]{x^3}";

/*
 * Прогоняет демо-формулу через рендерер Tex_AST_v2 и оборачивает в
 * стилизованный <div>. Используется блочный рендер (display-режим):
 * он выдаёт маркеры крупных операторов (U+E070…) с пределами
 * сверху/снизу для \sum — так же, как в документах. Результат
 * содержит PUA-маркеры (U+E000…), которые installObjects() заменит
 * на inline-объекты.
 */
QString buildPreviewHtml()
{
    const std::string rendered = math_ast::render_block_formula(kPreviewFormula);
    return QStringLiteral("<div style='font-size:16pt; white-space:nowrap;'>")
        + QString::fromUtf8(rendered.data(), static_cast<int>(rendered.size()))
        + QStringLiteral("</div>");
}

/* Короткая подпись значения: 0.56 вместо 0.560000. */
QString scaleText(qreal value)
{
    return QLocale().toString(value, 'f', 2);
}

} // namespace

MathRenderDialog::MathRenderDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::MathRenderDialog)
    , m_initial(math::renderParams())
{
    ui->setupUi(this);

    loadFromParams(m_initial);

    /* Любое изменение значения — применить и показать результат. */
    auto hook = [this](auto *spin) {
        connect(spin, &std::decay_t<decltype(*spin)>::valueChanged,
                this, &MathRenderDialog::onParamEdited);
    };
    hook(ui->spinScriptScale);
    hook(ui->spinSuperScale);
    hook(ui->spinSubScale);
    hook(ui->spinSuperRise);
    hook(ui->spinSubDrop);
    hook(ui->spinPairRowGap);
    hook(ui->spinScriptGapX);
    hook(ui->spinHatGap);
    hook(ui->spinSqrtIndexGap);
    hook(ui->spinFracBarGap);
    hook(ui->spinOperatorAxisShift);
    hook(ui->spinOperatorGap);

    connect(ui->btnDefaults, &QPushButton::clicked,
            this, &MathRenderDialog::restoreDefaults);

    rebuildPreview();
    updateValuesLabel();
}

MathRenderDialog::~MathRenderDialog()
{
    delete ui;
}

void MathRenderDialog::onParamEdited()
{
    applyToGlobals();
    rebuildPreview();
    updateValuesLabel();
}

/*
 * Единственный путь пересборки превью. Порядок фиксирован: новый HTML,
 * затем обработчики inline-объектов, затем их установка — иначе
 * объект с форматированием остаётся без обработчика и рисуется как
 * ObjectReplacementCharacter.
 *
 * Кэш измерений сбрасывать не нужно: ключи math::cachedSize() содержат
 * renderParamsVersion(), а applyToGlobals() её увеличивает.
 */
void MathRenderDialog::rebuildPreview()
{
    QTextDocument *document = ui->previewView->document();

    ui->previewView->setHtml(buildPreviewHtml());

    math::registerAllHandlers(document);
    MarkdownMathObjects::installObjects(document);
}

void MathRenderDialog::updateValuesLabel()
{
    const math::RenderParams params = collectParams();

    ui->labelValues->setText(tr("Скрипты: кегль %1 (степени ×%2, индексы ×%3), "
                                "подъём %4, опускание %5, зазор пары %6, зазор X %7 em · "
                                "крышечка: зазор %8 em · корень: зазор индекса %12 em · "
                                "дробь %9 em · "
                                "операторы смещение %10, зазор %11 em")
                                 .arg(scaleText(params.scriptScale), scaleText(params.superScale),
                                      scaleText(params.subScale), scaleText(params.superRise),
                                      scaleText(params.subDrop), scaleText(params.pairRowGap),
                                      scaleText(params.scriptGapX), scaleText(params.hatGap),
                                      scaleText(params.fracBarGap), scaleText(params.operatorAxisShift),
                                      scaleText(params.operatorGap), scaleText(params.sqrtIndexGap)));
}

void MathRenderDialog::restoreDefaults()
{
    math::RenderParams defaults;
    loadFromParams(defaults);
    onParamEdited();
}

void MathRenderDialog::reject()
{
    /* Отмена — вернуть параметры, действовавшие до открытия диалога. */
    math::renderParams() = m_initial;
    math::clearRenderCaches();
    emit paramsChanged(m_initial);
    QDialog::reject();
}

void MathRenderDialog::loadFromParams(const math::RenderParams &params)
{
    ui->spinScriptScale->setValue(params.scriptScale);
    ui->spinSuperScale->setValue(params.superScale);
    ui->spinSubScale->setValue(params.subScale);
    ui->spinSuperRise->setValue(params.superRise);
    ui->spinSubDrop->setValue(params.subDrop);
    ui->spinPairRowGap->setValue(params.pairRowGap);
    ui->spinScriptGapX->setValue(params.scriptGapX);
    ui->spinHatGap->setValue(params.hatGap);
    ui->spinSqrtIndexGap->setValue(params.sqrtIndexGap);
    ui->spinFracBarGap->setValue(params.fracBarGap);
    ui->spinOperatorAxisShift->setValue(params.operatorAxisShift);
    ui->spinOperatorGap->setValue(params.operatorGap);
}

math::RenderParams MathRenderDialog::collectParams() const
{
    math::RenderParams params;
    params.scriptScale = ui->spinScriptScale->value();
    params.superScale = ui->spinSuperScale->value();
    params.subScale = ui->spinSubScale->value();
    params.superRise = ui->spinSuperRise->value();
    params.subDrop = ui->spinSubDrop->value();
    params.pairRowGap = ui->spinPairRowGap->value();
    params.scriptGapX = ui->spinScriptGapX->value();
    params.hatGap = ui->spinHatGap->value();
    params.sqrtIndexGap = ui->spinSqrtIndexGap->value();
    params.fracBarGap = ui->spinFracBarGap->value();
    params.operatorAxisShift = ui->spinOperatorAxisShift->value();
    params.operatorGap = ui->spinOperatorGap->value();
    return params;
}

void MathRenderDialog::applyToGlobals()
{
    math::renderParams() = collectParams();
    math::clearRenderCaches();
    emit paramsChanged(math::renderParams());
}