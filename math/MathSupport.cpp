#include "MathSupport.h"

#include "MarkdownMathObjects.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetrics>
#include <QPalette>
#include <QPainter>
#include <QPixmap>
#include <QPixmapCache>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextFormat>
#include <QTextLayout>
#include <QTextLine>

#include <cmath>

namespace math {

RenderParams& renderParams()
{
    static RenderParams params;
    return params;
}

namespace {
/* Единый счётчик версии параметров (см. renderParamsVersion()). */
quint64& paramsVersionCounter()
{
    static quint64 counter = 1;
    return counter;
}
} // namespace

quint64 renderParamsVersion()
{
    return paramsVersionCounter();
}

void bumpRenderParamsVersion()
{
    ++paramsVersionCounter();
}

void clearRenderCaches()
{
    QPixmapCache::clear();
    /*
     * Кэши измерений и раскладки матриц ключуются строкой, включающей
     * renderParamsVersion(), поэтому увеличение версии делает их
     * записи недостижимыми. Явной очистки QHash-кэшей не требуется:
     * при переполнении они очищаются сами (см. cachedSize() и
     * math::matrix::layoutFor()).
     */
    bumpRenderParamsVersion();
}

/*
 * Кэш готовых изображений inline-объектов.
 *
 * При прокрутке QGraphicsView перерисовывает только открывшиеся
 * участки, но для каждого попавшего в них математического объекта
 * Qt заново вызывает drawObject(). Раньше каждый такой вызов
 * пересобирал мини-QTextDocument'ы (для дробей, корней, матриц и
 * т.п.), что давало заметную нагрузку на CPU именно во время
 * прокрутки. Теперь объект рисуется в QPixmap один раз, а при
 * повторной отрисовке картинка просто блитится. Ключ включает
 * содержимое, шрифт, цвет, масштаб устройства и размеры, поэтому
 * смена темы/шрифта/Dpi не даёт устаревших изображений.
 */
void drawCached(
    QPainter* painter,
    const QRectF& rect,
    const QString& key,
    const std::function<void(QPainter&, const QRectF&)>& render)
{
    if (!painter || rect.width() <= 0.0 || rect.height() <= 0.0) {
        return;
    }

    /*
     * Стандартный лимит QPixmapCache — 10 МБ; для страниц с большим
     * количеством формул этого мало, и картинки вытесняются прямо во
     * время прокрутки. 64 МБ покрывает типичный документ целиком.
     */
    static const bool cache_limit_initialized = []() {
        QPixmapCache::setCacheLimit(64 * 1024);
        return true;
    }();
    Q_UNUSED(cache_limit_initialized);

    const QColor color = painter->pen().color();

    qreal dpr = 1.0;
    if (painter->device()) {
        dpr = painter->device()->devicePixelRatioF();
    }

    const int pixel_width = qMax(1, static_cast<int>(std::ceil(rect.width() * dpr)));
    const int pixel_height = qMax(1, static_cast<int>(std::ceil(rect.height() * dpr)));

    const QString cache_key = key + QLatin1Char('|') + color.name(QColor::HexArgb) + QLatin1Char('|') + QString::number(dpr, 'g', 6) + QLatin1Char('|') + QString::number(pixel_width) + QLatin1Char('x') + QString::number(pixel_height);

    QPixmap pixmap;
    if (QPixmapCache::find(cache_key, &pixmap)) {
        painter->drawPixmap(rect.topLeft(), pixmap);
        return;
    }

    pixmap = QPixmap(pixel_width, pixel_height);
    pixmap.fill(Qt::transparent);

    {
        QPainter local_painter(&pixmap);
        local_painter.setPen(QPen(color));
        local_painter.scale(dpr, dpr);
        local_painter.translate(-rect.topLeft());
        render(local_painter, rect);
    }

    pixmap.setDevicePixelRatio(dpr);
    QPixmapCache::insert(cache_key, pixmap);

    painter->drawPixmap(rect.topLeft(), pixmap);
}

/*
 * Кэш результатов intrinsicSize() inline-объектов.
 *
 * QTextDocumentLayout вызывает intrinsicSize() при каждой раскладке
 * и перерисовке, а измерение дроби/корня/матрицы требует сборки
 * мини-QTextDocument'ов и парсинга их HTML. Для матриц это особенно
 * дорого: buildMatrixLayout() создаёт документ для каждой ячейки.
 * Ключ включает тип объекта, шрифт и содержимое, поэтому результат
 * переиспользуется между перерисовками прокрутки и не устаревает
 * при смене шрифта.
 */
QSizeF cachedSize(
    const QString& key,
    const std::function<QSizeF()>& measure)
{
    static QHash<QString, QSizeF> cache;

    /*
     * Версия параметров входит в ключ: после изменения параметров
     * рендера старые записи перестают находиться.
     */
    const QString full_key = QString::number(renderParamsVersion()) + QLatin1Char('|') + key;

    const auto it = cache.constFind(full_key);

    if (it != cache.constEnd()) {
        return it.value();
    }

    const QSizeF size = measure();

    if (cache.size() >= 8192) {
        cache.clear();
    }

    cache.insert(full_key, size);
    return size;
}

int objectTypeId(Kind kind)
{
    switch (kind) {
    case Kind::Frac:
        return QTextFormat::UserObject + 1;
    case Kind::Sqrt:
        return QTextFormat::UserObject + 2;
    case Kind::Hat:
        return QTextFormat::UserObject + 3;
    /* UserObject + 4 занят MarkdownSvgObject. */
    case Kind::Operator:
        return QTextFormat::UserObject + 5;
    /*
     * Регистрация SVG-обработчика идёт после math-обработчиков и
     * перекрыла бы тип + 4, поэтому \overline использует следующий
     * свободный тип.
     */
    case Kind::Overline:
        return QTextFormat::UserObject + 6;
    case Kind::Matrix:
        return QTextFormat::UserObject + 7;
    case Kind::BigOp:
        return QTextFormat::UserObject + 8;
    case Kind::Delimiter:
        return QTextFormat::UserObject + 9;
    case Kind::Script:
        return QTextFormat::UserObject + 10;
    }

    return QTextFormat::UserObject + 1;
}

/*
 * True, если часть дроби (числитель/знаменатель) сама содержит
 * вложенную формулу (дальнейший \frac, \sqrt, \hat). Такая часть
 * высокая, и для неё дробь обязан прижимать содержимое к
 * rect.bottom(), иначе знаменатель уйдёт за baseline и перекроет
 * следующий блок. Простая (однострочная) часть наоборот ставится
 * на math axis, чтобы дробь не всплывала относительно текста.
 */
bool containsNestedMath(const QString& part)
{
    for (const QChar& symbol : part) {
        const ushort code = symbol.unicode();

        if (code >= 0xE000 && code <= 0xE002) {
            return true;
        }
    }

    return false;
}

/*
 * Базовый шрифт математического объекта из формата с запасным
 * вариантом document->defaultFont().
 */
QFont resolveBaseFont(const QTextFormat& format, QTextDocument* document)
{
    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 && base_font.pixelSize() <= 0 && document) {
        base_font = document->defaultFont();
    }

    return base_font;
}

/*
 * True, если объект установлен с вертикальным выравниванием
 * AlignMiddle (тогда Qt сама делит его высоту на ascent/descent).
 */
bool isMiddleAligned(const QTextFormat& format)
{
    return format.toCharFormat().verticalAlignment() == QTextCharFormat::AlignMiddle;
}

/*
 * Qt резервирует под inline-объект intrinsicSize(). Для
 * QTextCharFormat::AlignMiddle QTextDocumentLayout делит высоту
 * объекта на ascent и descent относительно половины x-height:
 *   ascent  = (height + halfX) / 2
 *   descent = (height - halfX) / 2
 * Поэтому, зная желаемые выступы рисунка над и под базовой линией
 * (max_up и max_down), можно подобрать height так, чтобы рисунок
 * целиком помещался в rect. Это важно для частичной перерисовки:
 * объект, нарисованный за пределами rect, при blit-прокрутке
 * QGraphicsView обрезается по строке и оставляет артефакт.
 */
qreal middleAlignedHeight(qreal max_up, qreal max_down, const QFont& font)
{
    const qreal half_x = QFontMetrics(font).xHeight() / 2.0;

    const qreal height = qMax(2.0 * max_up - half_x, 2.0 * max_down + half_x);

    return qMax(height, half_x);
}

/*
 * Базовая линия строки для AlignMiddle-объекта по его rect.
 */
qreal middleAlignedBaseline(const QRectF& rect, const QFont& font)
{
    const qreal half_x = QFontMetrics(font).xHeight() / 2.0;

    const qreal descent = (rect.height() - half_x) / 2.0;

    return rect.bottom() - descent;
}

/*
 * HTML-содержимое диапазона [begin, endInclusive] документа.
 *
 * toPlainText() снимает форматирование (<sup>, <sub>, <i>), поэтому
 * содержимое дробей, корней и шляп извлекаем через выделение
 * QTextCursor: selection().toHtml() сохраняет вертикальное
 * выравнивание и курсив. Из полного HTML-документа берём только
 * фрагмент между маркерами StartFragment/EndFragment.
 */
QString extractHtmlFragment(QTextDocument* document, int begin, int endInclusive)
{
    if (!document || begin < 0 || endInclusive < begin) {
        return QString();
    }

    QTextCursor cursor(document);
    cursor.setPosition(begin);
    cursor.setPosition(qMin(endInclusive + 1, document->characterCount() - 1), QTextCursor::KeepAnchor);

    const QString html = cursor.selection().toHtml();

    const QString start_marker = QStringLiteral("<!--StartFragment-->");
    const QString end_marker = QStringLiteral("<!--EndFragment-->");

    int start = html.indexOf(start_marker);

    if (start >= 0) {
        start += start_marker.size();
    } else {
        /*
         * QTextDocumentFragment::toHtml() не всегда ставит
         * StartFragment (в Qt 6 его может не быть вовсе), но тело
         * документа всё равно присутствует. Берём содержимое <body>.
         */
        start = html.indexOf(QStringLiteral("<body"), Qt::CaseInsensitive);

        if (start >= 0) {
            start = html.indexOf(QLatin1Char('>'), start);
            start = start >= 0 ? start + 1 : 0;
        } else {
            start = 0;
        }
    }

    int end = html.indexOf(end_marker);

    if (end < 0 || end < start) {
        end = html.lastIndexOf(QStringLiteral("</body>"), Qt::CaseInsensitive);

        if (end < start) {
            end = html.size();
        }
    }

    QString fragment = html.mid(start, end - start);

    /*
     * Выделение внутри списка/таблицы/цитаты Qt оборачивает в
     * структуру блоков (пустой <p>, <ul><li>, <table><tr><td> и
     * т.п.). Для мини-документа формулы нужен только inline-HTML:
     * иначе мини-документ унаследует список и нарисует маркеры
     * перед числителем, знаменателем и корнем.
     */
    static const QRegularExpression empty_paragraph(QStringLiteral("<p\\b[^>]*>(?:\\s|&nbsp;|<br\\s*/?>)*</p>"), QRegularExpression::CaseInsensitiveOption);

    fragment.remove(empty_paragraph);

    static const QRegularExpression block_tags(QStringLiteral("</?(?:p|li|ul|ol|h[1-6]|blockquote|table|tbody|thead|tr|td|th)\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);

    fragment.remove(block_tags);

    /*
     * Qt сериализует выделение с явными font-family/font-size от
     * исходного документа. В мини-документе эти декларации
     * перекрыли бы шрифт части (скриптовый, уменьшенный для дроби),
     * поэтому убираем их: кегль и гарнитуру задаёт defaultFont
     * мини-документа. Курсив и жирность (font-style/font-weight)
     * сохраняются — они часть содержимого (<i>, \mathbf).
     */
    static const QRegularExpression font_size(QStringLiteral("font-size\\s*:[^;\"]*;?"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression font_family(QStringLiteral("font-family\\s*:[^;\"]*;?"), QRegularExpression::CaseInsensitiveOption);

    fragment.remove(font_size);
    fragment.remove(font_family);

    return fragment.trimmed();
}

/*
 * Ascent первой строки мини-документа, то есть расстояние от его
 * верха до базовой линии. Нужен, чтобы поставить базовую линию
 * radicand'а на базовую линию строки, а не прижимать его низ
 * (вместе с descent) к rect.bottom().
 */
static qreal documentAscent(QTextDocument* document, qreal fallback)
{
    if (!document) {
        return fallback;
    }

    const QTextBlock block = document->firstBlock();

    if (!block.isValid() || !block.layout()) {
        return fallback;
    }

    const QTextLine line = block.layout()->lineAt(0);

    return line.isValid() ? line.ascent() : fallback;
}

/*
 * Измерение одного фрагмента формулы: размер мини-документа и
 * ascent его первой строки. Мини-документ строится один раз на
 * вызов (раньше для этих двух величин строилось два документа).
 */
PartMetrics measurePart(const QString& html, const QFont& font)
{
    std::unique_ptr<QTextDocument> part_document(minidoc::create(html, font));

    part_document->setTextWidth(-1.0);

    PartMetrics metrics;
    metrics.size = part_document->documentLayout()->documentSize();
    metrics.ascent = documentAscent(part_document.get(), metrics.size.height());

    return metrics;
}

namespace minidoc {

/* Дробь рисуется чуть меньше основного текста, как в TeX. */
QFont scaledFont(const QFont& base_font, qreal factor)
{
    QFont part_font = base_font;

    const qreal point_size = base_font.pointSizeF() > 0.0 ? base_font.pointSizeF() : static_cast<qreal>(base_font.pointSize());

    if (point_size > 0.0) {
        part_font.setPointSizeF(point_size * factor);
    } else {
        const int pixel_size = base_font.pixelSize();

        if (pixel_size > 0) {
            part_font.setPixelSize(qMax(1, static_cast<int>(pixel_size * factor)));
        }
    }

    return part_font;
}

/*
 * Создаёт мини-документ с одним фрагментом (числителем или
 * знаменателем). Обработчик дробей регистрируется здесь же,
 * поэтому вложенные \frac внутри числителя/знаменателя тоже
 * отрисуются корректно.
 */
std::unique_ptr<QTextDocument> create(const QString& html, const QFont& part_font)
{
    std::unique_ptr<QTextDocument> document(new QTextDocument);
    document->setDefaultFont(part_font);
    document->setDocumentMargin(0.0);

    math::registerAllHandlers(document.get());

    document->setHtml(QStringLiteral("<div style=\"white-space:nowrap;\">") + html + QStringLiteral("</div>"));

    MarkdownMathObjects::installObjects(document.get());

    return document;
}

void paint(QPainter* painter, QTextDocument* document)
{
    const QSizeF document_size = document->documentLayout()->documentSize();

    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, painter->pen().color());

    context.clip = QRectF(QPointF(0.0, 0.0), document_size);

    document->documentLayout()->draw(painter, context);
}

} // namespace minidoc

} // namespace math
