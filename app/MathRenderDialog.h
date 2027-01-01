#ifndef MATH_RENDER_DIALOG_H
#define MATH_RENDER_DIALOG_H

#include <QDialog>
#include "MathSupport.h"
#include "MarkdownMathObjects.h"

namespace Ui { class MathRenderDialog; }

/*
 * Диалог «Вид → Отображение формул…»: наглядная подстройка неявных
 * параметров рендера LaTeX-формуел (масштаб скриптов, частей дроби,
 * отступы матриц). Значения применяются сразу (live), чтобы результат
 * было видно в превью справа; при «Отмене» параметры возвращаются
 * к тем, что были до открытия диалога.
 */
class MathRenderDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MathRenderDialog(QWidget *parent = nullptr);
    ~MathRenderDialog();

signals:
    /* Эмитится при каждом изменении значения: параметры уже применены. */
    void paramsChanged(math::RenderParams params);

private slots:
    void onParamEdited();
    void restoreDefaults();

protected:
    void reject() override;

private:
    void loadFromParams(const math::RenderParams &params);
    math::RenderParams collectParams() const;
    void applyToGlobals();
    /* Единственная точка пересборки превью: HTML → обработчики → объекты. */
    void rebuildPreview();
    void updateValuesLabel();

    Ui::MathRenderDialog *ui;
    math::RenderParams m_initial;
};

#endif // MATH_RENDER_DIALOG_H