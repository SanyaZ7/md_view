# Пропажа операторов `+`, `=`, `−` в формулах

Дата: 21.12.2026
Изменённые файлы: `MarkdownMathObjects.cpp` (1 строка), `Tex_AST_v2/math_renderer.cpp` (пересборка)

---

## Симптом

В предпросмотре формул (`latex_demo.md`) не отображались знаки `+`, `=`, `−`: на их месте оставались пустые пробелы.
Остальные элементы (буквы, дроби, корни, индексы) рисовались нормально.

---

## Причина

Конфликт типов пользовательских inline-объектов `QTextObjectInterface`:

| Файл | Константа | Значение |
|------|-----------|----------|
| `MarkdownMathObjects.cpp` | `kOpObjectType` (оператор на math axis) | `QTextFormat::UserObject + 4` |
| `MarkdownSvgObject.cpp` | `kSvgObjectType` (SVG-картинка) | `QTextFormat::UserObject + 4` |

В `MarkdownGraphicsView::render_document()` порядок регистрации:

1. `MarkdownMathObjects::registerHandlers()` — `OperatorObject` для типа 4;
2. `MarkdownMathObjects::installObjects()` — операторы превращаются в объекты типа 4;
3. `MarkdownSvgObjects::registerHandler()` — **перезаписывает** обработчик типа 4 на `SvgObject`;
4. `MarkdownSvgObjects::installObjects()`.

В итоге операторы рисовал `SvgObject`, который ищет своё свойство (URL картинки); его нет → ничего не рисуется.
В headless-тесте без регистрации SVG-объектов знаки отображались, поэтому проблема сначала была спутана с устаревшей `libTex_AST_v2.so` (в ней действительно был отдельный баг с UTF-8-кодированием PUA-маркеров, уже исправленный в исходниках).

---

## Исправление

`kOpObjectType` перенесён на свободный номер:

```cpp
static const int kOpObjectType = QTextFormat::UserObject + 5;
```

Занятые номера: 1 — дробь, 2 — корень, 3 — шляпа, 4 — SVG, 5 — оператор.

Пересобрана `Tex_AST_v2` (`make -B`) и `build/Release_min_size/md_view`.

---

## Проверка

- Headless-рендер `latex_demo.md`: `x^2 + y^2 = z^2`, `E = mc^2`, `\alpha + \beta = \gamma + \delta`, `E = \gamma m c^2, \quad \gamma = ...` — все знаки на месте.
- В `build/Release_min_size/md_view` присутствует `OperatorObject`, бинарник пересобран после правки.
