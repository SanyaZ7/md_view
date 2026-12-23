# Оптимизация производительности прокрутки в режиме отрисовки Markdown

Дата: 23.12.2026
Изменённые файлы: `MarkdownGraphicsView.cpp`, `MarkdownMathObjects.cpp`

Тестовый файл: `matrix_render_test.md` (много блочных и inline-формул, матриц, систем).

---

## 1. Исходная проблема

После внедрения матриц и систем (см. `history/matrix_systems_rendering.md` и
`history/matrix_array_aligned_fix.md`) формулы отображались корректно, но
прокрутка ползунком в режиме отрисовки Markdown нагружала одно ядро CPU
примерно на 30% (процессор Xeon E5-2678 v3). Нужно было снизить нагрузку,
не ломая отображение формул.

---

## 2. Первый подход: кэш готовых изображений (QPixmapCache)

### 2.1. Гипотеза

При прокрутке `QGraphicsView` перерисовывает открывающиеся участки, и для
каждого попавшего в них математического объекта Qt заново вызывает
`drawObject()`. Каждый вызов:

- для дроби — создавал два мини-`QTextDocument` (числитель и знаменатель),
  парсил их HTML и раскладывал;
- для `\sqrt`, `\hat`, `\overline` — создавал мини-документ аргумента;
- для матрицы — пересобирал раскладку: по мини-документу **на каждую
  ячейку**, с парсингом HTML и расчётом ширин колонок/высот строк.

Выглядело это как очевидная причина нагрузки.

### 2.2. Что сделано

В `MarkdownMathObjects.cpp` добавлена общая функция `drawCachedMath()`:

```cpp
static bool drawCachedMath(
    QPainter* painter,
    const QRectF& rect,
    const QString& key,
    const std::function<void(QPainter&, const QRectF&)>& render);
```

- Объект рисуется в `QPixmap` один раз, при повторных вызовах картинка
  просто блитится через `painter->drawPixmap(rect.topLeft(), pixmap)`.
- Ключ кэша включает тип объекта, содержимое, шрифт, цвет пера,
  `devicePixelRatio` и пиксельные размеры — поэтому смена темы, шрифта,
  DPI или размера не даёт устаревшего изображения.
- Лимит `QPixmapCache` поднят с 10 МБ до 64 МБ
  (`QPixmapCache::setCacheLimit(64 * 1024)`), чтобы страницы с большим
  числом формул не вытесняли картинки прямо во время прокрутки.
- В ключ шрифта вместо `QFont::toString()` используется более дешёвый
  `QFont::key()`.
- Все пять `drawObject()` (дробь, корень, шляпа, черта, оператор, матрица)
  переведены на `drawCachedMath()`; код отрисовки перенесён в лямбду без
  изменения логики и геометрии.

### 2.3. Результат

Пользователь сообщил, что нагрузка снизилась «чуть, но не намного».
То есть гипотеза оказалась неполной: узкое место было не в отрисовке.

---

## 3. Вторая попытка: флаг ItemUsesExtendedStyleOption

### 3.1. Находка

В `MarkdownGraphicsView::render_document()` для `QGraphicsTextItem` не был
выставлен флаг `QGraphicsItem::ItemUsesExtendedStyleOption`. Без него
`option->exposedRect` в `paint()` равен всему `boundingRect()` элемента, и
`QTextDocumentLayout` на каждую перерисовку обходил и рисовал весь
документ, а не только открывшийся регион. При перетаскивании ползунка это
означало почти полную перерисовку страницы на каждом шаге.

### 3.2. Что сделано

В `MarkdownGraphicsView.cpp`:

- `item->setFlag(QGraphicsItem::ItemUsesExtendedStyleOption, true);` —
  теперь в `paint()` приходит реальный `exposedRect`, и раскладывается /
  рисуется только видимая часть.
- `setOptimizationFlag(QGraphicsView::DontSavePainterState, true)` —
  небольшая бесплатная экономия: view не сохраняет painter state перед
  отрисовкой каждого элемента.

### 3.3. Результат

Пользователь снова не увидел заметного падения нагрузки. Нужен был точный
профиль.

---

## 4. Профилирование через callgrind

### 4.1. Почему не perf

`perf record` не запустился: `kernel.perf_event_paranoid = 4`, а `sudo`
требовал пароль. Разрешить perf через `sysctl` не удалось. Вместо него
использован `valgrind --tool=callgrind` — он не требует привилегий и
считает выполненные инструкции (Ir).

### 4.2. Методика

1. Приложение запущено под callgrind:
   ```bash
   valgrind --tool=callgrind --callgrind-out-file=/tmp/callgrind.md_view.%p \
       build/Release_min_size/md_view matrix_render_test.md
   ```
2. После открытия окна счётчики обнулены через
   `callgrind_control -z <pid>`, чтобы в профиль попала только прокрутка.
3. Пользователь покрутил ползунок 10–15 секунд.
4. Снят дамп `callgrind_control -d <pid>` и разобран временным скриптом
   (агрегация self/inclusive cost по функциям из файла callgrind).

### 4.3. Результаты первого профиля (7,20 млрд Ir)

| Функция (inclusive) | Доля |
|---|---|
| `MatrixObject::intrinsicSize` | 79,35% |
| `buildMatrixLayout` | 79,52% |
| `FractionObject::makePartDocument` | 70,54% |
| `MarkdownMathObjects::installObjects` | 69,16% |
| `QGraphicsTextItem::paint` / `QTextDocumentLayout::draw` | 31,3% |
| `OperatorObject::intrinsicSize` | 21,56% |
| `SqrtObject::intrinsicSize` | 10,90% |
| `FractionObject::intrinsicSize` | 5,48% |
| `MatrixObject::drawObject` (весь путь) | 2,82% |

Главный вывод: **~80% времени уходило на `intrinsicSize()`, а не на
`drawObject()`**. `QTextDocumentLayout` вызывает `intrinsicSize()` при
каждой раскладке и перерисовке, а измерение матрицы пересобирало
мини-документ для каждой ячейки. Pixmap-кэш `drawObject()` на это никак не
влиял — отсюда и отсутствие заметного эффекта.

Дополнительно подтвердилось, что сам `drawInlineObject` (все
`drawObject`) — лишь ~2,9% профиля.

---

## 5. Основная оптимизация: кэш intrinsicSize и раскладки матриц

### 5.1. Что сделано в `MarkdownMathObjects.cpp`

Добавлен кэш результатов измерений:

```cpp
static QSizeF cachedMathSize(
    const QString& key,
    const std::function<QSizeF()>& measure);
```

- Хранит `QHash<QString, QSizeF>` (при переполнении — 8192 записи — очищается).
- Ключ включает тип объекта, `QFont::key()` и содержимое (HTML/символ).
- На него переведены `intrinsicSize()` для `FractionObject`,
  `SqrtObject`, `HatObject`, `OverlineObject`, `OperatorObject`.

Раскладка матрицы вынесена в отдельный кэш:

```cpp
static std::shared_ptr<MatrixLayout> matrixLayoutFor(
    const QString& content,
    const QFont& base_font);
```

- Хранит `QHash<QString, std::shared_ptr<MatrixLayout>>` (лимит 1024).
- Ключ — `base_font.key() + '|' + content`.
- Используется и в `MatrixObject::intrinsicSize()`, и в `drawObject()` —
  вместо повторного `buildMatrixLayout()`.

Логика разбора и отрисовки не менялась: кэшируются только результаты,
поэтому формулы отображаются так же, как раньше.

### 5.2. Результаты второго профиля (1,07 млрд Ir)

Суммарный объём инструкций за тот же сценарий прокрутки упал
с **7,20 млрд до 1,07 млрд — примерно в 6,7 раза**.

| Функция (inclusive) | До | После |
|---|---|---|
| `MatrixObject::intrinsicSize` | 79,35% | 3,88% |
| `FractionObject::makePartDocument` | 70,54% | 1,69% |
| `OperatorObject::intrinsicSize` | 21,56% | 1,08% |
| `SqrtObject::intrinsicSize` | 10,90% | < 0,1% |

Оставшиеся 19% в `QGraphicsView::paintEvent` — уже сама отрисовка
видимого текста и блит кэшированных pixmap формул. ~21% в
`installObjects`/`setHtml` — первичная сборка документа при
открытии/раскладке, не связанная с прокруткой. Пользователь отметил, что
даже под callgrind скролл стал идти без заметных лагов.

---

## 6. Итоговая оценка вклада оптимизаций

| Оптимизация | Оценка вклада |
|---|---|
| Кэш `intrinsicSize` + раскладки матриц | Основной выигрыш, в разы (~6,7x по Ir) |
| `ItemUsesExtendedStyleOption` + `DontSavePainterState` | Часть общего выигрыша, точный замер не выделялся |
| Pixmap-кэш `drawObject` (`drawCachedMath`) | ~5–10%: по профилю весь `drawInlineObject` ≈ 2,9%, без кэша он вырос бы в несколько раз |

Точную долю pixmap-кэша можно получить, временно отключив его при
сохранении остальных оптимизаций и сняв ещё один callgrind-профиль.

---

## 7. Замечания на будущее

- Основная нагрузка при прокрутке шла не от отрисовки, а от повторных
  измерений (`intrinsicSize`) математических inline-объектов.
- При изменении логики `intrinsicSize`/`buildMatrixLayout` нужно помнить о
  кэшах: ключ должен включать все параметры, влияющие на результат
  (шрифт, содержимое, выравнивание).
- `QGraphicsTextItem` в `QGraphicsView` стоит создавать с
  `ItemUsesExtendedStyleOption`, иначе частичная перерисовка не работает.
- Для профилирования без прав root подходит `valgrind --tool=callgrind`
  с обнулением счётчиков через `callgrind_control -z` и снятием дампа
  через `callgrind_control -d`.
