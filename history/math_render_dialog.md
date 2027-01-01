# Отчёт по внедрению пункта «Вид → Отображение формул…»

Дата: 01.01.2027
Статус: внедрено; live-превью починено (§6.5), визуальная проверка за пользователем.
Связанный план: `plan/math_render_dialog_live_preview.md`
Изменённые файлы: `math/MathSupport.h`, `math/MathSupport.cpp`, `math/MathInlineObjects.cpp`, `math/MatrixLayout.h`, `math/MatrixLayout.cpp`, `app/MathRenderDialog.h`, `app/MathRenderDialog.cpp`, `app/MathRenderDialog.ui` (новые), `app/mainwindow.h`, `app/mainwindow.cpp`, `app/mainwindow.ui`, `app/settingsdialog.cpp`, `app/settingsdialog.ui`, `app/settings.h`, `app/settings.cpp`, `app/editorwidget.h`, `app/editorwidget.cpp`, `CMakeLists.txt`

---

## 1. Задача

Добавить в меню «Вид» пункт «Отображение формул…» с шорткатом и отдельным диалогом (.ui), позволяющим наглядно подстраивать неявные параметры рендера LaTeX-формуел: масштаб нижних индексов и степеней, масштаб частей дроби, отступы матриц. Мотивация — агент-генератор может недостаточно точно учитывать пожелания пользователя к виду формул, поэтому параметры должны быть доступны для ручной настройки с немедленной визуальной проверкой.

---

## 2. Контекст: где жили неявные параметры

До внедрения параметры рендера были разбросаны константами:

- `math::kScriptScale = 0.56` (`math/MathSupport.h`) — масштаб скриптов (нижние индексы, степени, пределы `\sum`/`\int`). Использовался в трёх местах `MathInlineObjects.cpp`: `measureBigOp()`, `drawBigOp()` и `measureScript()`.
- Магическое число `0.9` — масштаб частей inline-дроби (числитель/знаменатель), захардкожено в двух вызовах `scaledFont(base_font, 0.9)` в `FractionObject::intrinsicSize()` / `drawObject()`.
- `math::matrix::kHPad = 8.0`, `kVPad = 3.0`, `kDelimPad = 5.0`, `kDelimGap = 4.0` (`math/MatrixLayout.h`) — отступы сетки матриц и зазор разделителей; использовались в `MatrixLayout.cpp` (раскладка) и `MathInlineObjects.cpp` (отрисовка `MatrixObject::drawObject()`).

Дополнительный фактор — три уровня кэшей, завязанных на эти параметры:

1. `QPixmapCache` в `math::drawCached()` — готовые растры inline-объектов;
2. `QHash<QString, QSizeF>` в `math::cachedSize()` — размеры из `intrinsicSize()`;
3. `QHash<QString, shared_ptr<MatrixLayout>>` в `math::matrix::layoutFor()` — раскладки матриц.

Ключи кэшей 2 и 3 включали только шрифт и содержимое, поэтому при смене параметров устаревшие записи продолжали бы находиться — потребовалась инвалидация.

---

## 3. Решение

### 3.1. Runtime-параметры (`math/MathSupport.h/.cpp`)

Добавлены:

- `struct math::RenderParams` с полями `scriptScale`, `fracPartScale`, `matrixHPad`, `matrixVPad`, `delimPad`, `delimGap`. Значения по умолчанию совпадают с историческими константами, поэтому без вмешательства вид не меняется.
- `math::renderParams()` — глобальный экземпляр параметров (function-local static).
- Счётчик версии параметров (`renderParamsVersion()` / `bumpRenderParamsVersion()`, file-static в `MathSupport.cpp`).
- `math::clearRenderCaches()` — очищает `QPixmapCache` и увеличивает счётчик версии.

Инвалидация кэшей сделана через версию в ключе, а не через явную очистку QHash-кэшей:

- `cachedSize()` теперь строит полный ключ как `<версия>|<ключ>`;
- `math::matrix::layoutFor()` — аналогично;
- ключ растра матрицы в `MatrixObject::drawObject()` тоже включает версию.

Старые записи после смены параметров просто перестают находиться и вытесняются при переполнении кэшей (существующие лимиты 8192/1024 записей сохранены).

### 3.2. Замена констант на параметры

- `MathInlineObjects.cpp`: три использования `math::kScriptScale` → `math::renderParams().scriptScale`; два использования `0.9` → `math::renderParams().fracPartScale`.
- `MatrixLayout.h`: `kHPad/kVPad/kDelimPad/kDelimGap` из `inline constexpr qreal` превращены в `inline qreal kXxx()` — функции, читающие `math::renderParams()`. Имена и место объявления сохранены, поэтому вызовы в `MatrixLayout.cpp` и `MathInlineObjects.cpp` изменились только добавлением скобок.
- `kScriptScale` оставлен как default-значение поля `RenderParams::scriptScale`.

### 3.3. Диалог (`app/MathRenderDialog.h/.cpp/.ui`)

Новый файл `.ui` по образцу `settingsdialog.ui`: шесть `QDoubleSpinBox`/`QSpinBox` (масштаб скриптов 0.30–1.50, масштаб частей дроби 0.50–1.50, четыре отступа матриц 0–64 px), кнопка «По умолчанию», стандартные ОК/Отмена.

Справа — живое превью. Изначально это были `QGraphicsView` + `QGraphicsScene` с `QGraphicsTextItem`, но позже виджет заменён на `QTextEdit` (readOnly) — см. §6.2. Формула прогоняется через `math_ast::render_inline_formula()` (`buildPreviewHtml()`), обработчики inline-объектов регистрируются через `math::registerAllHandlers()` + `MarkdownMathObjects::installObjects()`.

Поведение live: каждое изменение спинбокса сразу пишет значения в `math::renderParams()`, вызывает `clearRenderCaches()` и эмитит сигнал `paramsChanged(math::RenderParams)`. При «Отмене» (`reject()` override) параметры откатываются к тем, что были до открытия диалога (сохранены в `m_initial`), кэши сбрасываются, сигнал тоже эмитится.

> **Важно (см. §6.5):** пока диалог открыт, он — единственный писатель `math::renderParams()`. Слоты на `paramsChanged` в `MainWindow` только перерисовывают вкладки и не должны переписывать параметры из `m_settings`.

Техническая деталь сборки: `QAbstractSpinBox::valueChanged` не существует (сигнал объявлен отдельно в `QSpinBox`/`QDoubleSpinBox` с разными типами — `int` и `double`), а initializer-list смешанных типов не выводился в C++11. Итог — шаблонный лямбда-хелпер `hook`, использующий `&std::decay_t<decltype(*spin)>::valueChanged`.

### 3.4. Меню и шорткат (`app/mainwindow.ui/.h/.cpp`)

- В `mainwindow.ui` в меню «Вид» добавлен action `actionMathRender` («Отображение формул…», шорткат **Ctrl+Shift+M**, отделён сепаратором от «Настроек»).
- Слот `MainWindow::showMathRenderDialog()` создаёт диалог на стеке, подключает его `paramsChanged` к перерисовке всех вкладок и вызывает `exec()`.

### 3.5. Перерисовка вкладок (`app/editorwidget.h/.cpp`)

Добавлен публичный метод `EditorWidget::reparseMarkdown()` — принудительная перекомпиляция Markdown и переустановка документа в предпросмотре (в отличие от `updateMarkdownView()`, который работает только в rendered-режиме). Вызывается для всех вкладок из нового приватного метода `MainWindow::applyMathRenderParams()`.

> **Важно (см. §6.5):** `applyMathRenderParams()` — только перерисовка вкладок. Запись в `math::renderParams()` и сброс кэшей в нём запрещены, иначе live-значения диалога затираются.

### 3.6. Сохранение настроек (`app/settings.h/.cpp`)

- В `Settings` добавлено поле `math::RenderParams mathRender`.
- `loadSettings()`/`saveSettings()` читают/пишут шесть значений в секцию `[math]` файла `settings.ini` (`scriptScale`, `fracPartScale`, `matrixHPad`, `matrixVPad`, `delimPad`, `delimGap`) с дефолтами из default-конструктора `RenderParams`.
- При старте `MainWindow` применяет загруженные параметры к `math::renderParams()` до открытия вкладок.
- В `closeEvent` добавлен вызов `saveSettings(m_settings)` — раньше настройки сохранялись только при приёме диалога «Настройки», теперь параметры формул гарантированно доезжают до диска при выходе.

### 3.7. Дубль в «Настройках» (`app/settingsdialog.ui/.cpp`)

В обычный диалог настроек добавлена кнопка «Отображение формул…», открывающая тот же `MathRenderDialog` (модально, поверх). Это осознанное дублирование: пользователь, ищущий настройку через Ctrl+,, находит её там же.

### 3.8. Сборка (`CMakeLists.txt`)

В `PROJECT_SOURCES` добавлены `app/MathRenderDialog.cpp/.h/.ui`. AUTOMOC/AUTOUIC подхватывают их автоматически; ручной `#include "*.moc"` не требуется (согласно правилам проекта).

---

## 4. Проверка

- Пересобран `md_view` (`build/Release_min_size`, cmake, Qt6) — без ошибок и предупреждений в новых файлах.
- Headless-запуск (`QT_QPA_PLATFORM=offscreen`) с `samples/matrix_render_test.md` — приложение стартует, не падает; параметры по умолчанию совпадают с прежними константами, вид формул не изменился.
- Визуальная проверка в GUI (открытие диалога по Ctrl+Shift+M, live-обновление превью, сохранение между запусками) — остаётся за пользователем.

Проверка после исправления live-превью (§6.5): повторная сборка `build/Release_min_size` без ошибок и предупреждений. Визуальное сравнение размеров элементов при движении спинбоксов — за пользователем.

---

## 5. Замечания для будущих изменений

- Протокол PUA-маркеров (`U+E000…`) не затрагивался; значения маркеров фиксированы и менять их нельзя.
- Форматы ключей кэша (`"frac|"`, `"sqrt-size|"` …) — часть runtime-контракта; версия параметров добавлена только в `cachedSize()`, `layoutFor()` и ключ растра матрицы, остальные ключи не тронуты.
- Не вынесены в диалог: масштабы крупных операторов (`1.6`/`1.45` в `measureBigOp()`), зазор скриптов пары (`0.5*em`/`0.3*em` в `measureScript()`), геометрия radical/hat/overline в `MarkdownMathObjects.h`. При необходимости их можно добавить в `RenderParams` по той же схеме: поле → спинбокс в `.ui` → чтение через `renderParams()`.
- Диалог не имеет кнопки «Отмена всех изменений до открытия» отдельно от крестика окна — оба пути ведут в `reject()` с откатом; при закрытии по крестику Qt вызывает именно `reject()`, так что поведение согласовано.
- Перестройку документа превью выполняет только `MathRenderDialog::rebuildPreview()` (§6.5). Любое новое место, которое хочет обновить превью, должно вызывать его, а не собирать последовательность «`setHtml` → обработчики → объекты» заново.

---

## 6. Итеративные исправления (01.01.2027, вечер)

### 6.1. Проблема: превью показывало raw LaTeX как plain text

**Симптом:** при открытии диалога «Отображение формул…» превью справа показывало исходный текст формулы (`x_i^2 + \frac{a+b}{c} ...`) вместо отрендеренной формулы.

**Причина:** в `app/MathRenderDialog.cpp` константа `kPreviewHtml` содержала raw LaTeX, обёрнутый в `<div>`, и передавалась напрямую в `QGraphicsTextItem::setPlainText()`. Qt не парсит HTML в `QGraphicsTextItem` — он показывает его как literal-текст. В основном пайплайне формулы проходят через `math_ast::render_inline_formula()` / `render_block_formula()`, которые выдают HTML с PUA-маркерами (`U+E000…`), и только потом `installObjects()` заменяет их на inline-объекты.

**Исправление (commit 1):**
- Заменена константа `kPreviewHtml` на `kPreviewFormula` (чистый LaTeX без HTML-обёртки).
- Добавлена функция `buildPreviewHtml()`, которая прогоняет формулу через `math_ast::render_inline_formula()` и оборачивает результат в стилизованный `<div>`.
- Добавлен `#include "math_renderer.h"`.

**Результат:** сборка прошла, но превью показывало HTML-теги как literal-текст (`<i>x</i><sup>2</sup>...`), потому что `QGraphicsTextItem` не парсит HTML.

### 6.2. Проблема: QGraphicsTextItem не парсит HTML

**Симптом:** после первого исправления превью показывало HTML-теги как plain text вместо отрендеренной формулы.

**Причина:** `QGraphicsTextItem` работает только с plain text; он не парсит HTML-теги `<span>`, `<i>`, `<b>` и CSS-классы, которые выдаёт рендерер `Tex_AST_v2`. В основном пайплайне используется `QTextEdit` (через `MarkdownGraphicsView`), который умеет работать с HTML через `setHtml()`.

**Исправление (commit 2):**
- Заменён виджет превью в `app/MathRenderDialog.ui`: `QGraphicsView` → `QTextEdit` (readOnly).
- В `app/MathRenderDialog.cpp` убраны includes для `QGraphicsScene`/`QGraphicsTextItem`, добавлен `QTextEdit`.
- Вызов `setHtml()` вместо создания сцены и `addText()`.

**Результат:** сборка прошла, формула отобразилась корректно (скрипты, дробь, матрица видны). Но при первом же нажатии на стрелочку спинбокса формула превращалась в plain text с PUA-маркерами.

### 6.3. Проблема: размер элементов не меняется при изменении параметров

**Симптом:** при перемещении спинбоксов (масштаб скриптов, частей дроби, отступы матриц) размер элементов в превью **не меняется**. Формула остаётся статичной.

**Установленная причина (две независимые, обе исправлены в §6.5):**

1. **Гонка параметров — главная.** `MathRenderDialog::applyToGlobals()` пишет `math::renderParams()` и эмитит `paramsChanged`, на который `MainWindow` подключён слотом `applyMathRenderParams()`. Тот делал `math::renderParams() = m_settings.mathRender` — то есть каждое изменение спинбокса немедленно откатывалось к сохранённым настройкам. Из параметров в превью не менялся ни один.

2. **Перестройка документа была разбросана.** `setHtml()` в `onParamEdited()` и в конструкторе дублировали последовательность «HTML → обработчики → объекты» без единой точки; порядок нигде не был зафиксирован.

**Что НЕ является причиной (проверено, не тратить время):**

- «Qt кэширует `intrinsicSize()` внутри `QTextDocument`» — нет. `QTextDocumentLayout` вызывает `intrinsicSize()` при каждой раскладке, а кэш измерений в `math::cachedSize()` уже версионирован (ключ = `<версия>|<ключ>`, `MathSupport.cpp`).
- «`setDocumentLayout(nullptr)` сбросит кэш» — так делать нельзя: layout создаёт документ, отрисовка сломается.
- «`document()->clear()` нужен перед `setHtml()`» — не нужен, `setHtml()` заменяет содержимое целиком.
- «`setModified(true)` + `viewport()->update()` заставит пересчитать размеры» — нет, это не сбрасывает layout inline-объектов.
- «`registerAllHandlers()` не заставляет объекты перерисоваться» — регистрация обработчика и установка объектов это разные вещи; проблема не в этом.

**Бесплодные попытки (сохранены, чтобы не повторять):** `setModified(true)` + `viewport()->update()`; `setHtml()` без повторной регистрации обработчиков (давало plain text с PUA-маркерами).

### 6.4. Проверка фактического вывода рендерера

Отдельное предположение («демо-формула не покрывает часть параметров, потому что `\frac` даёт display-дробь `U+E080`, а индексы рендерятся HTML-`<sup>`/`<sub>`») **не подтвердилось**. Проверено зондом по `math_ast::render_inline_formula()`:

| Конструкция в `kPreviewFormula` | Фактический вывод | Объект |
|---|---|---|
| `\frac{\hbar^2}{2m}` | `U+E000 … U+E001 … U+E002` | `FractionObject`, `display == false` → `fracPartScale` ✔ |
| `\hbar^2`, `\psi_1`, `\lambda_i`, `e^{i\pi}` | `U+E090 <режим> U+E091 … U+E092` | `ScriptObject` → `scriptScale` ✔ |
| `x_a^b`, `\sum_{i=1}^{N}` | `U+E093 … U+E094 … U+E095` | `ScriptObject` (пара) → `scriptScale` ✔ |
| `\begin{pmatrix} … \end{pmatrix}` | `U+E060 … U+E061` | `MatrixObject` → `matrixHPad`/`matrixVPad`/`delimPad`/`delimGap` ✔ |
| `=`, `+` | `U+E040 … U+E041` | `OperatorObject` (параметров нет) |

Вывод: display-режим дроби (`U+E080`) `render_inline_formula()` **не выдаёт** — он остаётся за `render_block_formula()`. Демо-формула покрывала все шесть параметров изначально, расширять её не потребовалось. Это зафиксировано комментарием над `kPreviewFormula` в `MathRenderDialog.cpp`.

### 6.5. Исправление (01.01.2027)

**`app/mainwindow.cpp`** — `applyMathRenderParams()` больше не пишет `math::renderParams()` и не вызывает `clearRenderCaches()`: он только перерисовывает вкладки. Во время работы диалога единственным источником параметров является сам диалог (он уже записал значения и сбросил кэши). Загрузка из настроек осталась в конструкторе `MainWindow`.

**`app/settingsdialog.cpp/.h`** — вложенный `MathRenderDialog` (кнопка в «Настройках») теперь сохраняет результат в `m_mathRender` при `Accepted`, и `settings()` возвращает его. Без этого «ОК» в диалоге настроек возвращал параметры к прежним.

**`app/MathRenderDialog.cpp/.h/.ui`** —
- единый приватный `rebuildPreview()`: `setHtml()` → `registerAllHandlers()` → `installObjects()`. Вызывается из конструктора и `onParamEdited()`. Никаких `setModified()`, `setDocumentLayout(nullptr)`, `clear()`.
- строка-индикатор `labelValues` с текущими значениями всех шести параметров — дешёвая диагностика «спинбокс → `renderParams()`» без отладчика.

**Сборка:** `build/Release_min_size` без ошибок и предупреждений. Визуальная проверка live-превью — за пользователем.

### 6.6. Уроки для будущих изменений

- Live-параметры не должны иметь второго писателя. Если у глобального состояния есть диалог-редактор, слоты на его сигнал должны только перерисовывать UI, а не перезаписывать состояние из хранилища.
- Перед тем как винить кэши Qt, стоит проверить фактический вывод собственного рендерера зондом — это дешевле и точнее, чем разбор гипотез.
- Перестройка документа с inline-объектами — всегда тройка «HTML → обработчики → установка объектов». Держать её в одном методе, а не в каждом вызывающем месте.