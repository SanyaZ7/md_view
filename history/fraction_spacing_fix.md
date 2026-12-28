# Отчёт по зазору между числителем и знаменателем дроби

Дата: 28.12.2026
Изменённые файлы: `math/MathInlineObjects.cpp`, `math/MarkdownMathObjects.h`

---

## 1. Проблема

Внутристрочные дроби с высокими частями (например, `$\frac{-b \pm \sqrt{D}}{2a}$` из `samples/test_latex.md`) выглядели разреженными: между числителем, чертой и знаменателем оставалось слишком много пустого пространства.

---

## 2. Причина

Вертикальные границы части дроби вычислялись по полной высоте мини-документа (`documentLayout()->documentSize().height()`), а не по фактическому содержимому.

Части с inline-объектами (`\sqrt`, `\hat`, `\overline`, вложенный `\frac`) создаются с выравниванием `QTextCharFormat::AlignMiddle`. Для таких объектов Qt резервирует симметричный rect: сверху и снизу добавляется одинаковый пустой отступ, компенсирующий половину x-height (`middleAlignedHeight()`). Этот невидимый «воздух» входил в `num_size.height()`/`den_size.height()` и раздвигал числитель и знаменатель, хотя на экране там ничего не рисовалось.

Дополнительно зазор до черты (`kFracBarGap`) был равен 4 px, а отсчитывался от полной высоты мини-документа, что усиливало эффект.

---

## 3. Решение

- `math/MathInlineObjects.cpp`:
  - добавлена структура `PartBox` (ширина, `ascent`, `descent`) — фактические визуальные границы части дроби;
  - добавлены `measureFractionPart()` и `visualDescent()`: `ascent` берётся из раскладки мини-документа (`math::measurePart()`), `descent` — по содержимому. Для обычного текста это `QFontMetricsF(font).descent()`; для `\sqrt`/`\hat`/`\overline` рекурсивно учитывается descent аргумента; для вложенной дроби — её `geom.descent`;
  - `fractionGeometry()` переведена на `PartBox`: в режиме `simple` высота и `descent` считаются от `ascent + descent` частей, в режиме `nested` — от визуальных границ, а не от полной высоты документа;
  - `intrinsicSize()` и `drawObject()` позиционируют числитель и знаменатель по их базовым линиям с зазором `kFracBarGap` от визуальных границ (`num_baseline = bar_y - gap - num_box.descent`, `den_baseline = bar_y + gap + den_box.ascent`);
  - удалён устаревший `FractionObject::measurePart()` (измерение теперь общее — `measureFractionPart()`).
- `math/MarkdownMathObjects.h`:
  - удалено объявление `FractionObject::measurePart()`;
  - `kFracBarGap` уменьшен с 4 до 2.

---

## Проверка

- Пересобран `md_view` (`build/Release_min_size`, cmake) — без ошибок.
- Headless-Qt-рендер (`QT_QPA_PLATFORM=offscreen`, `QTextDocument` + `drawContents` в PNG):
  - `samples/test_latex.md` — дробь `\frac{-b \pm \sqrt{D}}{2a}` стала компактной, выравнивание с соседним текстом сохранено;
  - `samples/matrix_render_test.md` — матрицы, системы и вложенные дроби без регрессий;
  - отдельный набор дробей (`\frac{a}{g}`, `\frac{g}{y}`, `\frac{\sqrt{x}}{y}`, `\frac{x}{\sqrt{y}}`, `\frac{\frac{a}{b}}{c}`, `\frac{1}{2}`) — зазоры ровные, десцендеры (`g`, `y`) не обрезаются.

В самом приложении визуально не проверялось.
