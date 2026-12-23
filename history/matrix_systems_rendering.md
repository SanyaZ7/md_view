# Отчёт по отрисовке матриц и систем

Дата: 23.12.2026
Изменённые файлы: `Tex_AST_v2/expression_types.h`, `Tex_AST_v2/math_lexer.cpp`, `Tex_AST_v2/math_parser.h`, `Tex_AST_v2/math_parser.cpp`, `Tex_AST_v2/math_renderer.cpp`, `MarkdownMathObjects.h`, `MarkdownMathObjects.cpp`

Тестовый файл: `matrix_render_test.md` (`pmatrix`, `cases`, `matrix`, `align`).

---

## 1. Задача

Окружения матриц и систем (`\begin{pmatrix}...\end{pmatrix}`, `\begin{cases}`, `\begin{matrix}`, `\begin{align}`) отображались как сырой код. Требовалось рендерить их как в других редакторах: сетка ячеек с разделителями (скобки у `pmatrix`, фигурная скобка у `cases`, без разделителей у `matrix`/`align`).

Архитектура следует существующей: рендерер `Tex_AST_v2` кодирует сложные конструкции PUA-маркерами (Private Use Area), а Qt-слой (`MarkdownMathObjects`) превращает маркеры в inline-объекты `QTextObjectInterface`, которые рисуются произвольно (как `\frac`, `\sqrt`, `\hat`, `\overline`, операторы на математической оси).

---

## 2. Изменения по файлам

### `Tex_AST_v2/expression_types.h`

- В `TokenKind` добавлены `Amp` (`&`) и `NewRow` (`\\`).
- Добавлен узел AST `MatrixEnvironment`: имя окружения + `vector<vector<AstNodePtr>> rows` (строки ячеек).

### `Tex_AST_v2/math_lexer.cpp`

- `\\` разбирается в токен `NewRow` (в ветке обработки `\`, до проверки имени команды).
- `&` разбирается в токен `Amp` (в switch односимвольных токенов).

### `Tex_AST_v2/math_parser.h` / `math_parser.cpp`

- В `parse_command()` команда `begin` перенаправляется на новый метод `parse_environment()`.
- `parse_environment()` разбирает `\begin{env} ... \end{env}`:
  - поддерживаются `matrix`, `pmatrix`, `bmatrix`, `Bmatrix`, `vmatrix`, `cases`, `aligned`, `align`;
  - ячейки разделяются `Amp`, строки — `NewRow`;
  - ячейка может начинаться с `&=` (точка выравнивания в `align`): префиксный `=` хранится как `UnaryOperation('=')`.
- В `parse_multiplication()` `\end` исключён из начала неявного умножения (см. ошибку 3.2).

### `Tex_AST_v2/math_renderer.cpp`

- Новый узел `MatrixEnvironment` рендерится маркерной последовательностью:

  ```
  U+E060 <имя окружения> U+E064 <ячейка> [U+E063 <ячейка>]* [U+E062 <строка>]* U+E061
  ```

  где `U+E062` — разделитель строк, `U+E063` — разделитель ячеек.
- Префиксный `=` (из `align`) рендерится как оператор на математической оси с обычными отступами (`<span class="math-op"> = </span>`), чтобы не прижиматься к операнду.

### `MarkdownMathObjects.h` / `MarkdownMathObjects.cpp`

- Новый класс `MatrixObject` (`QTextObjectInterface`), тип объекта `QTextFormat::UserObject + 7` (следующий свободный: `+ 4` занят SVG, `+ 6` — `OverlineObject`).
- Маркеры: `kMatrixBegin/U+E060`, `kMatrixEnd/U+E061`, `kMatrixRowSep/U+E062`, `kMatrixCellSep/U+E063`, `kMatrixNameEnd/U+E064`.
- `registerHandlers()` регистрирует `MatrixObject`; в `installObjects()` добавлен тип `MatrixType = 5`, маркеры матрицы участвуют в обходе глубины вложенности.
- Внутренняя структура `MatrixLayout`: разбор содержимого объекта, построение мини-документов ячеек через `FractionObject::makePartDocument()` (значит, вложенные `\frac`, `\sqrt`, операторы внутри ячеек работают штатно), расчёт ширин колонок и высот строк.
- Отрисовка: сетка центрируется на математической оси строки (как в TeX); ячейки центрируются в своих колонках/строках; разделители рисуются глифами шрифта, растянутыми только по вертикали (`drawScaledGlyph()` через `QPainterPath::addText` + `scale(1, h/bbox.height())`).
- Разделители по окружению: `pmatrix` — `( )`, `bmatrix` — `[ ]`, `Bmatrix` — `{ }`, `vmatrix` — `| |`, `cases` — `{` слева, `matrix`/`align` — без разделителей.

---

## 3. Встреченные ошибки и способы преодоления

### 3.1. Компиляция: копирование `unique_ptr` в `vector`/`QList`

- `rows.push_back(row)` в парсере и `layout.rows.append(row)` в Qt-слое требовали копируемый элемент, а `AstNodePtr`/`MatrixCell` (с `unique_ptr<QTextDocument>`) копируются запрещённо.
- Преодоление: `std::move` при добавлении; в `MarkdownMathObjects.cpp` строки ячеек переведены с `QList<QList<MatrixCell>>` на `std::vector<std::vector<MatrixCell>>`, потому что `QList::append()` в Qt6 требует копируемость элементов. Также `qMax(0, size_t)` заменён на `qMax(0, static_cast<int>(...))`.

### 3.2. `\end` съедался неявным умножением

Симптом: `Синтаксическая ошибка: окружение 'cases' не закрыто` на валидном входе.

Причина: `parse_multiplication()` считает `TokenKind::Command` началом неявного умножения, поэтому `\end` после последней ячейки разбирается как операнд `x * \end`, а цикл окружения до проверки `\end` не доходит.

Преодоление (два уровня):

1. В цикле `parse_environment()` после ячейки без разделителя управление возвращается на вершину цикла вместо `break`.
2. В `parse_multiplication()` `\end` явно исключён из `starts_implicit`.

### 3.3. Ячейка `&= b + c` не парсилась

Симптом: `ожидалось число, имя, греческий символ, команда LaTeX или скобочная группа` — `parse_relation()` не принимает ведущий `=`.

Преодоление: в `parse_environment()` ведущий `=` разбирается отдельно и хранится как `UnaryOperation('=')`; рендерер рисует его маркером оператора с отступами.

### 3.4. Главное: разделители исчезали в приложении (HTML-обёртка в имени окружения)

Симптом: в приложении матрицы рендерились, но **без разделителей** (нет скобок у `pmatrix`, нет `{` у `cases`), хотя в изолированном headless-тесте разделители рисовались.

Диагностика: временные `fprintf` в `MatrixObject::intrinsicSize()` показали, что объект получает имя окружения вида

```
<span style=" font-family:'Noto Sans Math','DejaVu Sans','Noto Sans'; font-size:12pt;">pmatrix
```

Причина: CSS приложения (`MarkdownGraphicsView::setDocument()`) задаёт `font-family` для `.math-block`/`.math-inline`, и Qt при `setHtml()` оборачивает содержимое блока в `<span style=...>`. Функция `extractHtmlFragment()` извлекает HTML-фрагмент между маркерами вместе с этой обёрткой, поэтому `<span>` попадал в начало имени окружения, и сравнение `env == "pmatrix"` не срабатывало → `matrixDelimiters()` не назначал разделители.

Почему баг не был виден в первом тесте: headless-тест не использовал CSS приложения, поэтому `<span>`-обёртки в содержимом не было.

Преодоление: функция `matrixEnvName()` в `MarkdownMathObjects.cpp` извлекает из содержимого самый длинный латинский токен (`[A-Za-z]+`, `unicode() < 0x80`) и сравнивает его со списком известных окружений. Это устойчиво к любой HTML-разметке, которая может попасть во фрагмент.

Замечание по API Qt6: у `QChar` нет `isLatin1()` и нет `Letter_Latin` в `category()` — используется `symbol.isLetter() && symbol.unicode() < 0x80`.

---

## 4. Проверка

- `Tex_AST_v2` пересобран (`make`), CLI-харнесс `./Tex_AST_v2` подтверждает корректный AST для `pmatrix`, `cases`, `align`.
- `md_view` пересобран (`cmake --build build/Release_min_size`) — без ошибок.
- Headless-Qt-тест (offscreen, `QTextDocument` + `drawContents` в PNG) с **тем же CSS, что и в приложении** (`font-family:'Noto Sans Math'...`): все четыре окружения из `matrix_render_test.md` рендерятся с разделителями; вложенная дробь `\frac{1}{2}` рядом не сломана.