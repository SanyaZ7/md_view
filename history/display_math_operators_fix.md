# Отчёт по отрисовке блочных (display) формул

Дата: 28.12.2026
Изменённые файлы: `Tex_AST_v2/expression_types.h`, `Tex_AST_v2/math_lexer.h`, `Tex_AST_v2/math_lexer.cpp`, `Tex_AST_v2/math_parser.h`, `Tex_AST_v2/math_parser.cpp`, `Tex_AST_v2/math_renderer.cpp`, `Tex_AST_v2/math_renderer_symbols.h`, `Tex_AST_v2/math_renderer_symbols.cpp`, `math/MathSupport.h`, `math/MathSupport.cpp`, `math/MarkdownMathObjects.h`, `math/MarkdownMathObjects.cpp`, `math/MathInlineObjects.cpp`

---

## 1. Проблема

На белом скриншоте блочные формулы из `samples/test_latex.md` (раздел «5. Суммы и Интегралы») отрисовывались как обычный inline-текст:

- `\sum`, `\int`, `\iint` — обычного размера, пределы `i=1`/`n`, `a`/`b`, `D` стояли справа как верхний/нижний индекс, а не над/под знаком (у интеграла пределы справа — нормально, но знак должен быть крупнее);
- `\left[ \frac{x^3}{3} \right]_a^b` — квадратные скобки не растягивались по высоте дроби;
- дроби в блочном режиме были сжаты, как внутристрочные (масштаб 0.9);
- вокруг формул оставались большие пустые поля;
- в `f(x, y)` пропадал пробел после запятой;
- центрирование блочной формулы и выравнивание подписей по левому краю — **намеренное поведение, не исправлялось**.

---

## 2. Решение

### 2.1. display-режим в рендерере (`Tex_AST_v2`)

- `expression_types.h`:
  - в `Token` добавлено поле `bool stretchy` — помечает разделитель, стоящий после `\left`/`\right`;
  - в `Group` добавлено поле `bool stretchy` (конструктор получил параметр по умолчанию).
- `math_lexer.h` / `math_lexer.cpp`:
  - добавлен флаг `pending_stretchy`; `\left` и `\right` ставят его для следующего токена-разделителя (для пустого разделителя `.` сбрасывается без создания токена);
  - `Lexer::add()` переносит флаг в `Token::stretchy`.
- `math_parser.h` / `math_parser.cpp`:
  - `parse_parentheses()`, `parse_brackets()`, `parse_module()` принимают `bool stretchy` и сохраняют его в `Group`.
- `math_renderer.cpp`:
  - введён `RenderContext { bool display }`; `render_node()` принимает контекст;
  - `render_inline_formula()` рендерит с `display = false`, `render_block_formula()` — с `display = true`; выделена общая функция `render_formula()`;
  - внутри ячеек матриц, пределов и частей дробей display-режим выключается (TeX text-стиль);
  - добавлены маркеры PUA:
    - `U+E070 <символ> U+E071 <режим> U+E072 <низ> U+E073 <верх> U+E074` — крупный оператор с пределами (`a` — увеличенный глиф с пределами сверху/снизу: `\sum`, `\prod`, `\bigcup`; `b` — обычный глиф с пределами сверху/снизу: `\lim`, `\max`; `s` — увеличенный глиф с пределами справа: `\int`, `\iint`, `\iiint`, `\oint`);
    - `U+E075 U+E076 <левая> U+E077 <правая> U+E078 <содержимое> U+E079` — растяжимые скобки `\left...\right` в display-режиме;
    - `U+E080 <числитель> U+E081 <знаменатель> U+E082` — полноразмерная дробь в display-режиме;
  - в `render_node()` для `Power`/`Subscript` добавлено распознавание оператора с пределами (`extract_scripted_operator()`), чтобы целиком передать его внешнему слою;
  - запятая после оператора теперь отделяется `&#160;` вместо обычного пробела, который схлопывался Qt.
- `math_renderer_symbols.h` / `math_renderer_symbols.cpp`:
  - добавлены предикаты `is_big_operator_name()`, `is_integral_operator_name()`, `is_limits_operator_name()`.

### 2.2. Inline-объекты для новых маркеров (`math/`)

- `MathSupport.h`:
  - добавлены константы маркеров `BigOp*` (`0xE070..0xE074`), `Delimiter*` (`0xE075..0xE079`), `DisplayFrac*` (`0xE080..0xE082`);
  - в `enum class Kind` добавлены `BigOp` и `Delimiter`;
  - в `Range` добавлено поле `bool display`;
  - в `math::prop` добавлены свойства `Display`, `BigOpMode`, `BigOpLow`, `BigOpHigh`, `DelimLeft`, `DelimRight`.
- `MathSupport.cpp`:
  - `objectTypeId()` возвращает `UserObject + 8` для `BigOp` и `UserObject + 9` для `Delimiter`.
- `MarkdownMathObjects.h`:
  - объявлены классы `BigOperatorObject` и `DelimiterObject` (`Q_OBJECT` + `QTextObjectInterface`, `intrinsicSize()`/`drawObject()`).
- `MarkdownMathObjects.cpp`:
  - `scanRanges()` распознаёт новые открывающие/закрывающие маркеры и запоминает `display` для диапазона дроби;
  - `registerHandlers()` регистрирует `BigOperatorObject` и `DelimiterObject`;
  - `installObjects()` создаёт форматы для `Kind::BigOp` (символ, режим, нижний/верхний предел) и `Kind::Delimiter` (левая/правая скобки, HTML содержимого), для `Kind::Frac` устанавливает свойство `Display`.
- `MathInlineObjects.cpp`:
  - `FractionObject::intrinsicSize()`/`drawObject()`: в display-режиме части дроби набираются полным размером (`part_font = base_font`), иначе по-прежнему `scaledFont(base_font, 0.9)`;
  - реализованы `BigOperatorObject`: `measureBigOp()`/`drawBigOp()` — увеличение глифа через `QPainterPath` (коэффициенты 1.6 для `\sum`-класса и 1.45 для интегралов), пределы — мини-документы в шрифте 0.7, центрирование на math axis, режимы `'a'`/`'b'`/`'s'`;
  - реализованы `DelimiterObject`: `measureDelimiter()`/`drawDelimiterObject()` — содержимое рисуется мини-документом по базовой линии, скобки — через `math::matrix::drawDelimiter()` с высотой `max(натуральная, высота содержимого + 4px)`;
  - оба объекта используют общие кэши `cachedSize()`/`drawCached()`.

---

## 3. Проверка

- Пересобрана `Tex_AST_v2` (`make -C Tex_AST_v2`) — без ошибок и предупреждений.
- Пересобран `md_view` (`build/Release_min_size`, cmake) — без ошибок.
- Временным CLI-харнессом проверен HTML-вывод `render_block_formula()`/`render_inline_formula()` для `\sum`, `\int`, `\iint`, `\lim` и inline-`\sum`: маркеры формируются как задумано, inline-режим не изменился.
- В самом приложении визуально не проверялось — проверка возложена на пользователя (скриншоты офскрин-рендера не использовались).

---

## 4. Доработка отрисовки (28.12.2026)

Изменённые файлы: `Tex_AST_v2/math_renderer.cpp`, `math/MathSupport.h`, `math/MathSupport.cpp`, `math/MarkdownMathObjects.h`, `math/MarkdownMathObjects.cpp`, `math/MathInlineObjects.cpp`, `math/MatrixLayout.cpp`.

- **Степени и индексы** теперь не через `<sup>/<sub>`, а отдельным inline-объектом `ScriptObject` (маркеры `U+E090 <режим> U+E091 <HTML> U+E092`). Скриптовый размер 0.7, показатель поднимается на 0.32 высоты строки, индекс опускается на 0.12; вложенные скрипты работают через мини-документ.
- **Пределы `\sum`** набираются в компактном контексте (`RenderContext::compact`): операторы внутри пределов и индексов идут без пробелов (`i=1`), как в TeX.
- **Неявное умножение**: `is_tight_pair()` теперь считает слитными пару перед `(` (`f(x, y)`, `n(n+1)`) и любую пару с числом слева (`2n`, `2(n+1)`).
- **Растяжимые скобки** `[ ] ( ) |` рисуются путём постоянной толщины (`drawBracketGlyph()` в `MatrixLayout.cpp`), а не масштабированием глифа; толщина не зависит от высоты. `{ }` по-прежнему через `drawBraceGlyph()`.
- **Отступы блочных формул**: `margin` у `.math-block` уменьшен с 12px до 6px, так как строка с `AlignMiddle`-объектом уже резервирует место под выступы.
- Сборка `Tex_AST_v2` и `md_view` проходит без ошибок. Визуальная проверка — на пользователе.

### Повторная доработка скриптов

- Скриптовый размер уменьшен с 0.7 до 0.62 (`kScriptScale` в `MathInlineObjects.cpp`).
- Пара «нижний индекс + верхний индекс» у одного основания (`a_i^2`, `\right]_a^b`) теперь рисуется столбиком одним объектом: новые маркеры `U+E093 <низ> U+E094 <верх> U+E095`, `Kind::Script` с `sep`, режим `'b'`; в `ScriptObject` низ и верх центрируются по общей ширине. Раньше они шли последовательно друг за другом.

### Третья итерация скриптов

- Скриптовый масштаб вынесен в `math::kScriptScale` (`MathSupport.h`) и уменьшен до 0.56 — теперь один и тот же для степеней/индексов (`ScriptObject`) и пределов крупных операторов (`measureBigOp`/`drawBigOp`, раньше там оставалось 0.7).
- Верхний и нижний скрипты пары разнесены по вертикали: `high_shift = 0.5em`, `low_shift = 0.3em` (поля `ScriptGeometry`, общие для измерения и отрисовки).
- Неявное умножение: после закрывающей скобки перед следующей открывающей возвращён тонкий пробел (`(n+1)(2n+1)`), для чего добавлен `ends_with_closing_group()`. `n(n+1)`, `f(x, y)`, `2n`, `2(n+1)` по-прежнему слитно.
