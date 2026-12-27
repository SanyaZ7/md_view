#include "MarkdownMathObjects.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextFormat>
#include <QTextLayout>
#include <QTextLine>
#include <QTextObject>
#include <QTextOption>
#include <QLineF>
#include <QPixmap>
#include <QPixmapCache>
#include <QHash>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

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
static bool drawCachedMath(
    QPainter* painter,
    const QRectF& rect,
    const QString& key,
    const std::function<void(QPainter&, const QRectF&)>& render)
{
    if (!painter || rect.width() <= 0.0 || rect.height() <= 0.0) {
        return false;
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

    const int pixel_width =
        qMax(1, static_cast<int>(std::ceil(rect.width() * dpr)));
    const int pixel_height =
        qMax(1, static_cast<int>(std::ceil(rect.height() * dpr)));

    const QString cache_key =
        key
        + QLatin1Char('|')
        + color.name(QColor::HexArgb)
        + QLatin1Char('|')
        + QString::number(dpr, 'g', 6)
        + QLatin1Char('|')
        + QString::number(pixel_width)
        + QLatin1Char('x')
        + QString::number(pixel_height);

    QPixmap pixmap;
    if (QPixmapCache::find(cache_key, &pixmap)) {
        painter->drawPixmap(rect.topLeft(), pixmap);
        return true;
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
    return true;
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
static QSizeF cachedMathSize(
    const QString& key,
    const std::function<QSizeF()>& measure)
{
    static QHash<QString, QSizeF> cache;

    const auto it = cache.constFind(key);

    if (it != cache.constEnd()) {
        return it.value();
    }

    const QSizeF size = measure();

    if (cache.size() >= 8192) {
        cache.clear();
    }

    cache.insert(key, size);
    return size;
}

/*
 * Маркеры дроби из Private Use Area, которые генерирует
 * math_renderer для \frac{...}{...}:
 *
 *   U+E000 <числитель> U+E001 <знаменатель> U+E002
 *
 * MarkdownGraphicsView превращает эту последовательность в
 * inline-объект (QTextObjectInterface), который рисуется
 * вертикально и не приводит к переносу строки в QTextDocument.
 */
static const QChar kFracBegin(QChar(0xE000));
static const QChar kFracSep(QChar(0xE001));
static const QChar kFracEnd(QChar(0xE002));

/*
 * Тип пользовательского объекта для QTextObjectInterface.
 * Значение произвольное, но должно быть стабильным.
 */
static const int kFracObjectType = QTextFormat::UserObject + 1;

/*
 * Ключи QTextCharFormat::property(), через которые в объект
 * передаются числитель и знаменатель дроби.
 */
static const int kFracNumProperty = QTextFormat::UserProperty + 1;
static const int kFracDenProperty = QTextFormat::UserProperty + 2;

/*
 * Маркеры PUA для \sqrt и \hat:
 *   U+E010 <radicand> U+E011
 *   U+E020 <argument> U+E021
 */
static const QChar kSqrtBegin(QChar(0xE010));
static const QChar kSqrtEnd(QChar(0xE011));
static const QChar kHatBegin(QChar(0xE020));
static const QChar kHatEnd(QChar(0xE021));

/*
 * Маркеры операторов на математической оси:
 *   U+E040 <символ> U+E041
 */
static const QChar kOpBegin(QChar(0xE040));
static const QChar kOpEnd(QChar(0xE041));

/*
 * Маркеры \overline:
 *   U+E050 <аргумент> U+E051
 */
static const QChar kOverlineBegin(QChar(0xE050));
static const QChar kOverlineEnd(QChar(0xE051));

/*
 * Маркеры окружений матриц и систем:
 *   U+E060 <имя окружения> U+E064 <ячейка> [U+E063 <ячейка>]*
 *           [U+E062 <строка>]* U+E061
 */
static const QChar kMatrixBegin(QChar(0xE060));
static const QChar kMatrixEnd(QChar(0xE061));
static const QChar kMatrixRowSep(QChar(0xE062));
static const QChar kMatrixCellSep(QChar(0xE063));
static const QChar kMatrixNameEnd(QChar(0xE064));
/* U+E065 открывает спецификацию колонок array (c|c), U+E066 — \hline. */
static const QChar kMatrixSpecBegin(QChar(0xE065));
static const QChar kMatrixHline(QChar(0xE066));
/*
 * U+E067 / U+E068 передают явные разделители, приклеенные к матрице
 * (\left\{ \begin{aligned} ... \right.), когда у окружения своих
 * разделителей нет.
 */
static const QChar kMatrixLeftDelim(QChar(0xE067));
static const QChar kMatrixRightDelim(QChar(0xE068));

static const int kSqrtObjectType = QTextFormat::UserObject + 2;
static const int kHatObjectType = QTextFormat::UserObject + 3;
static const int kOpObjectType = QTextFormat::UserObject + 5;
/*
 * UserObject + 4 занят MarkdownSvgObject. Регистрация SVG-обработчика
 * идёт после math-обработчиков и перекрыла бы тип + 4, поэтому
 * \overline использует следующий свободный тип.
 */
static const int kOverlineObjectType = QTextFormat::UserObject + 6;
static const int kMatrixObjectType = QTextFormat::UserObject + 7;

/*
 * Геометрия сетки матриц: отступы между ячейками и зазор, на который
 * разделители (скобки) выступают за сетку.
 */
static const qreal kMatrixHPad = 8.0;
static const qreal kMatrixVPad = 3.0;
static const qreal kMatrixDelimPad = 5.0;
static const qreal kMatrixDelimGap = 4.0;

/*
 * True, если часть дроби (числитель/знаменатель) сама содержит
 * вложенную формулу (дальнейший \frac, \sqrt, \hat). Такая часть
 * высокая, и для неё дробь обязан прижимать содержимое к
 * rect.bottom(), иначе знаменатель уйдёт за baseline и перекроет
 * следующий блок. Простая (однострочная) часть наоборот ставится
 * на math axis, чтобы дробь не всплывала относительно текста.
 */
static bool containsNestedMath(const QString& part)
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
 * Единая геометрия дроби для intrinsicSize() и drawObject().
 *
 * bar_offset — расстояние от базовой линии строки вверх до черты;
 * height — желаемый выступ над базовой линией; descent — выступ под
 * базовой линией. По height и descent intrinsicSize() подбирает
 * высоту объекта (с учётом AlignMiddle), а drawObject() рисует от
 * вычисленной базовой линии. Так измерение и отрисовка не
 * разъезжаются, а свисающий знаменатель входит в rect объекта и
 * перерисовывается при blit-прокрутке.
 *
 * Два режима, выбираемые по типу знаменателя:
 *
 *   simple (знаменатель без вложенной формулы): черта ставится на
 *     math axis, знаменатель слегка провисает ниже базовой линии
 *     (как в TeX). Это убирает всплытие простых дробей.
 *
 *   nested (знаменатель содержит \frac/\sqrt/\hat): знаменатель
 *     прижимается к базовой линии, весь контент дроби вписан в
 *     выступ над ней, descent == 0.
 */
struct FracGeom {
    qreal bar_offset = 0.0;
    qreal height = 0.0;
    qreal descent = 0.0;
};

/*
 * Шрифт математического объекта из формата с запасным вариантом
 * document->defaultFont().
 */
static QFont mathBaseFont(
    const QTextFormat& format,
    QTextDocument* document)
{
    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    return base_font;
}

/*
 * True, если объект установлен с вертикальным выравниванием
 * AlignMiddle (тогда Qt сама делит его высоту на ascent/descent).
 */
static bool isMiddleAligned(const QTextFormat& format)
{
    return format.toCharFormat().verticalAlignment()
        == QTextCharFormat::AlignMiddle;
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
static qreal middleAlignedHeight(
    qreal max_up,
    qreal max_down,
    const QFont& font)
{
    const qreal half_x =
        QFontMetrics(font).xHeight() / 2.0;

    const qreal height = qMax(
        2.0 * max_up - half_x,
        2.0 * max_down + half_x);

    return qMax(height, half_x);
}

/*
 * Базовая линия строки для AlignMiddle-объекта по его rect.
 */
static qreal middleAlignedBaseline(
    const QRectF& rect,
    const QFont& font)
{
    const qreal half_x =
        QFontMetrics(font).xHeight() / 2.0;

    const qreal descent =
        (rect.height() - half_x) / 2.0;

    return rect.bottom() - descent;
}

static FracGeom fractionGeometry(
    const QString& num,
    const QString& den,
    const QSizeF& num_size,
    const QSizeF& den_size,
    const QFont& base_font,
    qreal gap)
{
    FracGeom geom;

    if (containsNestedMath(num) || containsNestedMath(den)) {
        geom.bar_offset = den_size.height() + gap;
        geom.height =
            num_size.height() + den_size.height() + gap * 2.0;
        geom.descent = 0.0;
    } else {
        /*
         * Черта дроби должна лежать на той же math axis, что и
         * центры операторов (=, +, −) в OperatorObject:
         * половина x-height над базовой линией.
         */
        const QFontMetricsF base_fm(base_font);
        const qreal math_axis = base_fm.xHeight() * 0.5;

        geom.bar_offset = math_axis;
        geom.height = math_axis + gap + num_size.height();
        geom.descent =
            gap + den_size.height() - math_axis;
    }

    return geom;
}

/*
 * Содержимое radicand/argument передаётся в объект этим свойством.
 */
static const int kMathContentProperty = QTextFormat::UserProperty + 3;

/*
 * HTML-содержимое диапазона [begin, endInclusive] документа.
 *
 * toPlainText() снимает форматирование (<sup>, <sub>, <i>), поэтому
 * содержимое дробей, корней и шляп извлекаем через выделение
 * QTextCursor: selection().toHtml() сохраняет вертикальное
 * выравнивание и курсив. Из полного HTML-документа берём только
 * фрагмент между маркерами StartFragment/EndFragment.
 */
static QString extractHtmlFragment(
    QTextDocument* document,
    int begin,
    int endInclusive)
{
    if (!document || begin < 0 || endInclusive < begin) {
        return QString();
    }

    QTextCursor cursor(document);
    cursor.setPosition(begin);
    cursor.setPosition(
        qMin(endInclusive + 1, document->characterCount() - 1),
        QTextCursor::KeepAnchor);

    const QString html = cursor.selection().toHtml();

    const QString start_marker =
        QStringLiteral("<!--StartFragment-->");
    const QString end_marker =
        QStringLiteral("<!--EndFragment-->");

    int start = html.indexOf(start_marker);

    if (start >= 0) {
        start += start_marker.size();
    } else {
        /*
         * QTextDocumentFragment::toHtml() не всегда ставит
         * StartFragment (в Qt 6 его может не быть вовсе), но тело
         * документа всё равно присутствует. Берём содержимое <body>.
         */
        start = html.indexOf(
            QStringLiteral("<body"),
            Qt::CaseInsensitive);

        if (start >= 0) {
            start = html.indexOf(QLatin1Char('>'), start);
            start = start >= 0 ? start + 1 : 0;
        } else {
            start = 0;
        }
    }

    int end = html.indexOf(end_marker);

    if (end < 0 || end < start) {
        end = html.lastIndexOf(
            QStringLiteral("</body>"),
            Qt::CaseInsensitive);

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
    static const QRegularExpression empty_paragraph(
        QStringLiteral(
            "<p\\b[^>]*>(?:\\s|&nbsp;|<br\\s*/?>)*</p>"),
        QRegularExpression::CaseInsensitiveOption);

    fragment.remove(empty_paragraph);

    static const QRegularExpression block_tags(
        QStringLiteral(
            "</?(?:p|li|ul|ol|h[1-6]|blockquote|table|tbody|thead|tr|td|th)\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);

    fragment.remove(block_tags);

    return fragment.trimmed();
}

/*
 * Общий базовый функционал для inline-объектов, которые рисуют
 * один вложенный мини-документ (radicand у \sqrt, argument у \hat)
 * и измеряют его через FractionObject-хелперы.
 *
 * Шрифт здесь не уменьшается: \sqrt и \hat в TeX не меняют
 * размер аргумента. Уменьшение применяется только к дробям.
 */
static QSizeF measureMathPart(
    const QString& html,
    const QTextFormat& format,
    QTextDocument* document)
{
    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    std::unique_ptr<QTextDocument> part_document(
        FractionObject::makePartDocument(html, base_font));

    part_document->setTextWidth(-1.0);

    return part_document->documentLayout()->documentSize();
}

/*
 * Ascent первой строки мини-документа, то есть расстояние от его
 * верха до базовой линии. Нужен, чтобы поставить базовую линию
 * radicand'а на базовую линию строки, а не прижимать его низ
 * (вместе с descent) к rect.bottom().
 */
static qreal mathDocumentAscent(
    QTextDocument* document,
    qreal fallback)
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

static qreal measureMathPartAscent(
    const QString& html,
    const QTextFormat& format,
    QTextDocument* document)
{
    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    std::unique_ptr<QTextDocument> part_document(
        FractionObject::makePartDocument(html, base_font));

    part_document->setTextWidth(-1.0);

    return mathDocumentAscent(
        part_document.get(),
        part_document->documentLayout()->documentSize().height());
}

FractionObject::FractionObject() = default;

SqrtObject::SqrtObject() = default;

HatObject::HatObject() = default;

OverlineObject::OverlineObject() = default;

OperatorObject::OperatorObject() = default;

QSizeF FractionObject::measurePart(
    const QString& html,
    const QTextFormat& format)
{
    const QFont part_font =
        FractionObject::partFont(
            format.toCharFormat().font());

    std::unique_ptr<QTextDocument> part_document(
        FractionObject::makePartDocument(
            html,
            part_font));

    part_document->setTextWidth(-1.0);

    return part_document->documentLayout()->documentSize();
}


FractionObject* FractionObject::instance()
{
    // Единый экземпляр на всё приложение: его можно регистрировать
    // одновременно в основном и во вложенных мини-документах дробей.
    static FractionObject object;
    return &object;
}

QSizeF FractionObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString num =
        format.property(kFracNumProperty).toString();
    const QString den =
        format.property(kFracDenProperty).toString();

    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    const QString cache_key =
        QStringLiteral("frac-size|")
        + base_font.key()
        + QLatin1Char('|')
        + (isMiddleAligned(format) ? QLatin1Char('1') : QLatin1Char('0'))
        + QLatin1Char('|')
        + num
        + QLatin1Char('|')
        + den;

    return cachedMathSize(
        cache_key,
        [&]() -> QSizeF {
            const QSizeF num_size = measurePart(num, format);
            const QSizeF den_size = measurePart(den, format);

            const FracGeom geom = fractionGeometry(
                num, den, num_size, den_size, base_font, kFracBarGap);

            const qreal width =
                qMax(num_size.width(), den_size.width()) + kFracHPad * 2.0;

            const qreal height = isMiddleAligned(format)
                ? middleAlignedHeight(
                      geom.height,
                      geom.descent,
                      base_font)
                : geom.height;

            return QSizeF(width, height);
        });
}

void FractionObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString num =
        format.property(kFracNumProperty).toString();

    const QString den =
        format.property(kFracDenProperty).toString();

    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    const QString cache_key =
        QStringLiteral("frac|")
        + base_font.key()
        + QLatin1Char('|')
        + num
        + QLatin1Char('|')
        + den;

    drawCachedMath(
        painter,
        rect,
        cache_key,
        [&](QPainter& p, const QRectF& r) {
            const QFont part_font =
                FractionObject::partFont(base_font);

            std::unique_ptr<QTextDocument> num_document(
                FractionObject::makePartDocument(num, part_font));

            std::unique_ptr<QTextDocument> den_document(
                FractionObject::makePartDocument(den, part_font));

            num_document->setTextWidth(-1.0);
            den_document->setTextWidth(-1.0);

            const QSizeF num_size =
                num_document->documentLayout()->documentSize();

            const QSizeF den_size =
                den_document->documentLayout()->documentSize();

            /*
             * Геометрия дроби берётся из fractionGeometry() — того же
             * расчёта, что и в intrinsicSize(), поэтому измерение и
             * отрисовка не разъезжаются. bar_offset задаёт высоту черты над
             * базовой линией строки: для простой дроби это math axis (дробь
             * садится ровно на текст), для составной — весь контент вписан
             * в rect без перекрытия нижнего блока.
             */
            const FracGeom geom = fractionGeometry(
                num, den, num_size, den_size, base_font, kFracBarGap);

            const qreal baseline = isMiddleAligned(format)
                ? middleAlignedBaseline(r, base_font)
                : r.bottom();

            const qreal bar_y = baseline - geom.bar_offset;
            const qreal num_top =
                bar_y - kFracBarGap - num_size.height();
            const qreal den_top = bar_y + kFracBarGap;

            p.save();
            p.setPen(p.pen().color());

            // Числитель по центру.
            p.save();
            p.translate(
                r.left() + (r.width() - num_size.width()) / 2.0,
                num_top);
            FractionObject::paintDocument(
                &p,
                num_document.get());
            p.restore();

            // Знаменатель по центру.
            p.save();
            p.translate(
                r.left() + (r.width() - den_size.width()) / 2.0,
                den_top);
            FractionObject::paintDocument(
                &p,
                den_document.get());
            p.restore();

            // Горизонтальная черта между числителем и знаменателем.
            const qreal bar_half =
                qMax(num_size.width(), den_size.width()) / 2.0;

            p.drawLine(
                QLineF(
                    r.center().x() - bar_half,
                    bar_y,
                    r.center().x() + bar_half,
                    bar_y));

            p.restore();
        });
}

// Дробь рисуется чуть меньше основного текста, как в TeX.
QFont FractionObject::partFont(const QFont& base_font)
{
    QFont part_font = base_font;

    const qreal point_size =
        base_font.pointSizeF() > 0.0
            ? base_font.pointSizeF()
            : static_cast<qreal>(base_font.pointSize());

    if (point_size > 0.0) {
        part_font.setPointSizeF(point_size * 0.9);
    } else {
        const int pixel_size = base_font.pixelSize();

        if (pixel_size > 0) {
            part_font.setPixelSize(
                qMax(
                    1,
                    static_cast<int>(pixel_size * 0.9)));
        }
    }

    return part_font;
}

// Создаёт мини-документ с одним фрагментом (числителем или
// знаменателем). Обработчик дробей регистрируется здесь же,
// поэтому вложенные \frac внутри числителя/знаменателя тоже
// отрисуются корректно.
QTextDocument* FractionObject::makePartDocument(
    const QString& html,
    const QFont& part_font)
{
    QTextDocument* part_document = new QTextDocument;
    part_document->setDefaultFont(part_font);
    part_document->setDocumentMargin(0.0);

    MarkdownMathObjects::registerHandlers(part_document);

    part_document->setHtml(
        QStringLiteral("<div style=\"white-space:nowrap;\">") +
        html +
        QStringLiteral("</div>"));

    MarkdownMathObjects::installObjects(part_document);

    return part_document;
}

void FractionObject::paintDocument(
    QPainter* painter,
    QTextDocument* document)
{
    const QSizeF document_size =
        document->documentLayout()->documentSize();

    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(
        QPalette::Text,
        painter->pen().color());

    context.clip =
        QRectF(QPointF(0.0, 0.0), document_size);

    document->documentLayout()->draw(painter, context);
}

/*
 * Превращает маркерные последовательности U+E000..U+E002 в
 * inline-объекты (ObjectReplacementCharacter) внутри документа.
 */
void FractionObject::installFractionObjects(QTextDocument* document)
{
    if (!document) {
        return;
    }

    const QString plain = document->toPlainText();

    struct FractionRange {
        int begin = -1;
        int sep = -1;
        int end = -1;
    };

    QList<FractionRange> ranges;

    int depth = 0;
    int begin_pos = -1;
    int sep_pos = -1;

    for (int i = 0; i < plain.size(); ++i) {
        const QChar symbol = plain.at(i);

        if (symbol == kFracBegin) {
            if (depth == 0) {
                begin_pos = i;
            }

            ++depth;
        } else if (symbol == kFracSep) {
            if (depth == 1) {
                sep_pos = i;
            }
        } else if (symbol == kFracEnd) {
            --depth;

            if (depth == 0 &&
                begin_pos >= 0 &&
                sep_pos > begin_pos) {
                FractionRange range;
                range.begin = begin_pos;
                range.sep = sep_pos;
                range.end = i;
                ranges.append(range);

                begin_pos = -1;
                sep_pos = -1;
            }
        }
    }

    if (ranges.isEmpty()) {
        return;
    }

    QTextCursor cursor(document);

    // Замена справа налево, чтобы позиции предыдущих
    // диапазонов не сбивались.
    for (int r = ranges.size() - 1; r >= 0; --r) {
        const FractionRange& range = ranges.at(r);

        const QString num =
            extractHtmlFragment(
                document,
                range.begin + 1,
                range.sep - 1);

        const QString den =
            extractHtmlFragment(
                document,
                range.sep + 1,
                range.end - 1);

        cursor.setPosition(range.begin);
        cursor.setPosition(
            range.end + 1,
            QTextCursor::KeepAnchor);

        QFont base_font = cursor.charFormat().font();

        if (base_font.pointSizeF() <= 0.0 &&
            base_font.pixelSize() <= 0) {
            base_font = document->defaultFont();
        }

        QTextCharFormat object_format;
        object_format.setFont(base_font);
        object_format.setVerticalAlignment(
            QTextCharFormat::AlignMiddle);

        object_format.setObjectType(kFracObjectType);
        object_format.setProperty(kFracNumProperty, num);
        object_format.setProperty(kFracDenProperty, den);

        cursor.insertText(
            QString(QChar(QChar::ObjectReplacementCharacter)),
            object_format);
    }
}

/*
 * Inline-объект \sqrt{...}: рисует radical слева и полную
 * надчёркивающую черту (vinculum) над всем подкорренным выражением.
 */
SqrtObject* SqrtObject::instance()
{
    static SqrtObject object;
    return &object;
}

QSizeF SqrtObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString html =
        format.property(kMathContentProperty).toString();

    const QFont base_font =
        mathBaseFont(format, document);

    const QString cache_key =
        QStringLiteral("sqrt-size|")
        + base_font.key()
        + QLatin1Char('|')
        + html;

    return cachedMathSize(
        cache_key,
        [&]() -> QSizeF {
            const QSizeF content = measureMathPart(
                html,
                format,
                document);

            const qreal ascent =
                measureMathPartAscent(html, format, document);

            const qreal width =
                kRadicalWidth + content.width() + kRightPad;

            // Базовая линия radicand'а ставится на базовую линию строки,
            // поэтому над ней нужно ровно ascent + зазор под винкулум.
            // Descent (хвосты букв) теперь входит в descent inline-объекта,
            // чтобы строка и её перерисовка учитывали свисающую часть.
            const qreal max_up = ascent + kVinculumGap;
            const qreal max_down = content.height() - ascent;
            const qreal height = middleAlignedHeight(
                max_up,
                max_down,
                base_font);

            return QSizeF(width, height);
        });
}

void SqrtObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString content_html =
        format.property(kMathContentProperty).toString();

    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    const QString cache_key =
        QStringLiteral("sqrt|")
        + base_font.key()
        + QLatin1Char('|')
        + content_html;

    drawCachedMath(
        painter,
        rect,
        cache_key,
        [&](QPainter& p, const QRectF& r) {
            std::unique_ptr<QTextDocument> content_document(
                FractionObject::makePartDocument(
                    content_html,
                    base_font));

            content_document->setTextWidth(-1.0);

            const QSizeF content =
                content_document->documentLayout()->documentSize();

            const qreal radical_x = r.left();
            const qreal radicand_x =
                r.left() + kRadicalWidth;

            /*
             * Базовая линия radicand'а должна совпадать с базовой линией
             * строки, как у обычного текста и у \hat. Раньше низ документа
             * (вместе с descent, например хвостом g) прижимался к низу
             * rect, и весь radicand всплывал на величину descent
             * относительно соседнего текста.
             */
            const qreal ascent =
                mathDocumentAscent(content_document.get(), content.height());

            const qreal baseline =
                middleAlignedBaseline(r, base_font);

            const qreal content_top_y = baseline - ascent;
            const qreal vinculum_y = content_top_y - kVinculumGap;
            const qreal baseline_y = baseline;

            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(
                QPen(p.pen().color(), 1.2));

            // Radicand.
            p.save();
            p.translate(
                radicand_x,
                content_top_y);
            FractionObject::paintDocument(
                &p,
                content_document.get());
            p.restore();

            // Vinculum (горизонтальная черта над всем подкоренным).
            p.drawLine(
                QLineF(
                    radicand_x,
                    vinculum_y,
                    r.right(),
                    vinculum_y));

            // Radical: короткая ножка вниз + длинная диагональ вверх.
            p.drawLine(
                QLineF(
                    radical_x,
                    baseline_y - kRadicalWidth * 0.6,
                    radical_x + kRadicalWidth * 0.32,
                    baseline_y));

            p.drawLine(
                QLineF(
                    radical_x + kRadicalWidth * 0.32,
                    baseline_y,
                    radicand_x,
                    vinculum_y));

            p.restore();
        });
}

/*
 * Inline-объект \hat{...}: рисует circumflex (крышу) точно по центру
 * над аргументом, не смещая базовую линию строки.
 */
HatObject* HatObject::instance()
{
    static HatObject object;
    return &object;
}

QSizeF HatObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString html =
        format.property(kMathContentProperty).toString();

    const QFont base_font =
        mathBaseFont(format, document);

    const QString cache_key =
        QStringLiteral("hat-size|")
        + base_font.key()
        + QLatin1Char('|')
        + html;

    return cachedMathSize(
        cache_key,
        [&]() -> QSizeF {
            const QSizeF content = measureMathPart(
                html,
                format,
                document);

            const QFontMetrics part_fm(base_font);

            const qreal width =
                qMax(
                    content.width(),
                    static_cast<qreal>(kHatWidth));

            // Верх крыши и ascent аргумента — над базовой линией, хвосты
            // аргумента (descent) — под ней.
            const qreal max_up = qMax(
                static_cast<qreal>(part_fm.ascent()),
                static_cast<qreal>(part_fm.capHeight()) +
                    kHatGap + kHatHeight);
            const qreal max_down =
                content.height() - part_fm.ascent();
            const qreal height = middleAlignedHeight(
                max_up,
                max_down,
                base_font);

            return QSizeF(width + kRightPad, height);
        });
}

void HatObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString content_html =
        format.property(kMathContentProperty).toString();

    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    const QString cache_key =
        QStringLiteral("hat|")
        + base_font.key()
        + QLatin1Char('|')
        + content_html;

    drawCachedMath(
        painter,
        rect,
        cache_key,
        [&](QPainter& p, const QRectF& r) {
            const QFontMetrics part_fm(base_font);

            std::unique_ptr<QTextDocument> content_document(
                FractionObject::makePartDocument(
                    content_html,
                    base_font));

            content_document->setTextWidth(-1.0);

            const QSizeF content =
                content_document->documentLayout()->documentSize();

            const qreal content_x =
                r.left() +
                (r.width() - kRightPad - content.width()) / 2.0;

            /*
             * Baseline аргумента сажаем на базовую линию строки, чтобы H
             * не всплывал над остальной формулой.
             */
            const qreal baseline_y =
                middleAlignedBaseline(r, base_font);
            const qreal content_top_y =
                baseline_y - part_fm.ascent();

            // Основание крыши — вплотную над капительными буквами аргумента
            // (cap height), а не над ascent шрифта, иначе шапка сидит
            // слишком высоко над буквой.
            const qreal hat_base_y =
                baseline_y - part_fm.capHeight() - kHatGap;

            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);

            // Argument.
            p.save();
            p.translate(
                content_x,
                content_top_y);
            FractionObject::paintDocument(
                &p,
                content_document.get());
            p.restore();

            // Circumflex (крыша) по центру над аргументом.
            const qreal cx =
                r.left() +
                (r.width() - kRightPad) / 2.0;

            p.setPen(
                QPen(p.pen().color(), 1.2));

            p.drawLine(
                QLineF(
                    cx - kHatWidth / 2.0,
                    hat_base_y,
                    cx,
                    hat_base_y - kHatHeight));

            p.drawLine(
                QLineF(
                    cx,
                    hat_base_y - kHatHeight,
                    cx + kHatWidth / 2.0,
                    hat_base_y));

            p.restore();
        });
}

/*
 * Inline-объект \overline{...}: черта по всей ширине аргумента.
 * Геометрия повторяет \hat: базовая линия аргумента садится на
 * базовую линию строки, поэтому аргумент не всплывает относительно
 * текста.
 */
OverlineObject* OverlineObject::instance()
{
    static OverlineObject object;
    return &object;
}

QSizeF OverlineObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString html =
        format.property(kMathContentProperty).toString();

    const QFont base_font =
        mathBaseFont(format, document);

    const QString cache_key =
        QStringLiteral("overline-size|")
        + base_font.key()
        + QLatin1Char('|')
        + html;

    return cachedMathSize(
        cache_key,
        [&]() -> QSizeF {
            const QSizeF content = measureMathPart(
                html,
                format,
                document);

            const qreal ascent =
                measureMathPartAscent(html, format, document);

            const qreal width =
                qMax(content.width(), static_cast<qreal>(1.0)) + kRightPad;

            // Над базовой линией: ascent аргумента + зазор + толщина черты.
            const qreal max_up = ascent + kOverlineGap + 1.0;
            const qreal max_down = content.height() - ascent;
            const qreal height = middleAlignedHeight(
                max_up,
                max_down,
                base_font);

            return QSizeF(width, height);
        });
}

void OverlineObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString content_html =
        format.property(kMathContentProperty).toString();

    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    const QString cache_key =
        QStringLiteral("overline|")
        + base_font.key()
        + QLatin1Char('|')
        + content_html;

    drawCachedMath(
        painter,
        rect,
        cache_key,
        [&](QPainter& p, const QRectF& r) {
            std::unique_ptr<QTextDocument> content_document(
                FractionObject::makePartDocument(
                    content_html,
                    base_font));

            content_document->setTextWidth(-1.0);

            const QSizeF content =
                content_document->documentLayout()->documentSize();

            const qreal ascent =
                mathDocumentAscent(content_document.get(), content.height());

            const qreal baseline_y =
                middleAlignedBaseline(r, base_font);
            const qreal content_top_y = baseline_y - ascent;

            // Черта привязана к cap height аргумента, а не к ascent шрифта:
            // иначе она висит заметно выше заглавных букв.
            const QFontMetricsF fm(base_font);
            const qreal line_y =
                baseline_y - fm.capHeight() - kOverlineGap;

            p.save();

            // Аргумент.
            p.save();
            p.translate(r.left(), content_top_y);
            FractionObject::paintDocument(
                &p,
                content_document.get());
            p.restore();

            // Черта по всей ширине аргумента.
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(
                QPen(p.pen().color(), 1.2));

            p.drawLine(
                QLineF(
                    r.left(),
                    line_y,
                    r.left() + content.width(),
                    line_y));

            p.restore();
        });
}

/*
 * Inline-объект оператора на математической оси (=, +, −).
 *
 * Базовая линия строки восстанавливается из rect с учётом
 * AlignMiddle. Контур глифа измеряется через QPainterPath::addText
 * (точные метрики шрифта, без hinting-смещений), после чего
 * drawText рисует символ с базовой линией, сдвинутой так, чтобы
 * центр глифа оказался на math axis — половине x-height над
 * базовой линией.
 */
OperatorObject* OperatorObject::instance()
{
    static OperatorObject object;
    return &object;
}

static QFont operatorBaseFont(
    const QTextFormat& format,
    QTextDocument* document)
{
    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

    return base_font;
}

QSizeF OperatorObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString symbol =
        format.property(kMathContentProperty).toString();

    if (symbol.isEmpty()) {
        return QSizeF(0.0, 0.0);
    }

    const QFont base_font =
        operatorBaseFont(format, document);

    const QString cache_key =
        QStringLiteral("op-size|")
        + base_font.key()
        + QLatin1Char('|')
        + symbol;

    return cachedMathSize(
        cache_key,
        [&]() -> QSizeF {
            const QFontMetricsF fm(base_font);

            QPainterPath glyph_path;
            glyph_path.addText(0.0, 0.0, base_font, symbol);
            const QRectF glyph = glyph_path.boundingRect();

            const qreal math_axis = fm.xHeight() * 0.5;
            const qreal half_height =
                (glyph.bottom() - glyph.top()) / 2.0;

            /*
             * Объект выровнен по базовой линии (AlignBaseline): его низ
             * совпадает с baseline строки, а высота — выступ глифа над
             * ней. 1px запаса нужен, чтобы сглаживание не обрезалось по
             * верхнему краю rect.
             *
             * AlignMiddle здесь не подходит: если объект ниже строки,
             * Qt центрирует его по высоте строки, и восстановить baseline
             * по rect уже нельзя (операторы всплывали над math axis).
             */
            const qreal height = math_axis + half_height + 1.0;

            return QSizeF(
                fm.horizontalAdvance(symbol),
                height);
        });
}

void OperatorObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString symbol =
        format.property(kMathContentProperty).toString();

    if (symbol.isEmpty()) {
        return;
    }

    const QFont base_font =
        operatorBaseFont(format, document);

    const QString cache_key =
        QStringLiteral("op|")
        + base_font.key()
        + QLatin1Char('|')
        + symbol;

    drawCachedMath(
        painter,
        rect,
        cache_key,
        [&](QPainter& p, const QRectF& r) {
            const QFontMetricsF fm(base_font);

            QPainterPath glyph_path;
            glyph_path.addText(0.0, 0.0, base_font, symbol);

            const QRectF glyph = glyph_path.boundingRect();

            const qreal math_axis = fm.xHeight() * 0.5;
            const qreal baseline = r.bottom();
            const qreal baseline_y =
                baseline - math_axis - glyph.center().y();

            p.save();
            p.setFont(base_font);
            p.drawText(
                QPointF(r.left(), baseline_y),
                symbol);
            p.restore();
        });
}

/*
 * Inline-объект окружений матриц и систем.
 *
 * Содержимое между маркерами U+E060/U+E061 имеет вид:
 *
 *   <имя окружения> U+E064 <ячейка> [U+E063 <ячейка>]* [U+E062 ...]*
 *
 * Каждая ячейка — HTML-фрагмент, который отрисовывается своим
 * мини-документом (вложенные \frac, \sqrt и т.п. работают штатно).
 * Матрица центрируется на математической оси строки, как в TeX;
 * разделители рисуются глифами шрифта, растянутыми по высоте сетки.
 */
MatrixObject* MatrixObject::instance()
{
    static MatrixObject object;
    return &object;
}

MatrixObject::MatrixObject() = default;

/*
 * Одна ячейка матрицы: мини-документ с её содержимым и размер.
 */
namespace {

struct MatrixCell {
    std::unique_ptr<QTextDocument> document;
    QSizeF size;
};

/*
 * Имя окружения матрицы: только латинские буквы.
 *
 * Содержимое объекта извлекается из HTML документа (extractHtmlFragment),
 * поэтому перед именем может попасть HTML-обёртка, навязанная CSS
 * (например, <span style="font-family:..."> от .math-block). Имя
 * окружения по разметке не определяется надёжно, поэтому выбираем
 * из содержимого самый длинный токен из [A-Za-z]+ и сравниваем его
 * с известными именами.
 */
QString matrixEnvName(const QString& raw)
{
    static const QStringList known = {
        QStringLiteral("matrix"), QStringLiteral("pmatrix"),
        QStringLiteral("bmatrix"), QStringLiteral("Bmatrix"),
        QStringLiteral("vmatrix"), QStringLiteral("cases"),
        QStringLiteral("aligned"), QStringLiteral("align"),
        QStringLiteral("array")
    };

    QString best;

    auto is_latin_letter = [](const QChar& symbol) {
        return symbol.isLetter() && symbol.unicode() < 0x80;
    };

    for (int i = 0; i < raw.size(); ++i) {
        if (!is_latin_letter(raw.at(i))) {
            continue;
        }

        int end = i;
        while (end < raw.size() && is_latin_letter(raw.at(end))) {
            ++end;
        }

        const QString token = raw.mid(i, end - i);

        if (known.contains(token) && token.size() > best.size()) {
            best = token;
        }

        i = end - 1;
    }

    return best;
}

/*
 * Полная раскладка матрицы: ячейки, ширины колонок, высоты строк,
 * размеры сетки и разделителей. Строится один раз и используется
 * и в intrinsicSize(), и в drawObject(), чтобы измерение и
 * отрисовка не разъезжались.
 */
struct MatrixLayout {
    QString env;
    QString left_delim;
    QString right_delim;
    /* Спецификация колонок array (например, "c|c"). */
    QString column_spec;
    /* Границы колонок, по которым рисуются вертикальные линии. */
    QList<int> vlines;
    /* Индексы строк, перед которыми рисуется горизонтальная линия (\hline). */
    QList<int> hlines;
    /*
     * std::vector, а не QList: MatrixCell владеет мини-документом
     * через unique_ptr и не копируется, а QList::append() в Qt6
     * требует копируемость элементов.
     */
    std::vector<std::vector<MatrixCell>> rows;
    QList<qreal> col_widths;
    QList<qreal> row_heights;
    qreal grid_width = 0.0;
    qreal grid_height = 0.0;
    qreal delim_height = 0.0;
    qreal left_width = 0.0;
    qreal right_width = 0.0;
    qreal total_width = 0.0;
    qreal total_height = 0.0;
};

/*
 * Разделители по имени окружения: пустая строка — разделителя нет.
 */
void matrixDelimiters(const QString& env, QString* left, QString* right)
{
    if (env == QStringLiteral("pmatrix")) {
        *left = QStringLiteral("(");
        *right = QStringLiteral(")");
    } else if (env == QStringLiteral("bmatrix")) {
        *left = QStringLiteral("[");
        *right = QStringLiteral("]");
    } else if (env == QStringLiteral("Bmatrix")) {
        *left = QStringLiteral("{");
        *right = QStringLiteral("}");
    } else if (env == QStringLiteral("vmatrix")) {
        *left = QStringLiteral("|");
        *right = QStringLiteral("|");
    } else if (env == QStringLiteral("cases")) {
        *left = QStringLiteral("{");
        right->clear();
    } else {
        left->clear();
        right->clear();
    }
}

/*
 * Разбирает содержимое объекта и строит мини-документы ячеек.
 */
MatrixLayout buildMatrixLayout(
    const QString& content,
    const QFont& base_font)
{
    MatrixLayout layout;

    const int name_end = content.indexOf(kMatrixNameEnd);
    if (name_end < 0) {
        return layout;
    }

    /*
     * Перед kMatrixNameEnd могут идти дополнительные поля:
     *
     *   <env> [E065 <spec>] [E067 <left>] [E068 <right>] E064
     *
     * E065 — спецификация колонок array (c|c), E067/E068 — явные
     * разделители от \left...\right (например, \{ у aligned).
     */
    const QString header = content.left(name_end);

    auto field_pos = [&header](const QChar& marker) {
        return header.indexOf(marker);
    };

    int env_end = header.size();
    for (const QChar& marker : {kMatrixSpecBegin, kMatrixLeftDelim, kMatrixRightDelim}) {
        const int pos = field_pos(marker);
        if (pos >= 0 && pos < env_end) {
            env_end = pos;
        }
    }
    const QString env_part = header.left(env_end);

    auto field_value = [&header](const QChar& marker, const QList<QChar>& markers) {
        const int pos = header.indexOf(marker);
        if (pos < 0) {
            return QString();
        }
        int end = header.size();
        for (const QChar& other : markers) {
            const int other_pos = header.indexOf(other, pos + 1);
            if (other_pos >= 0 && other_pos < end) {
                end = other_pos;
            }
        }
        return header.mid(pos + 1, end - pos - 1);
    };

    const QList<QChar> markers = {kMatrixSpecBegin, kMatrixLeftDelim, kMatrixRightDelim};
    layout.column_spec = field_value(kMatrixSpecBegin, markers);
    const QString left_override = field_value(kMatrixLeftDelim, markers);
    const QString right_override = field_value(kMatrixRightDelim, markers);

    layout.env = matrixEnvName(env_part);
    matrixDelimiters(layout.env, &layout.left_delim, &layout.right_delim);
    if (!left_override.isEmpty()) {
        layout.left_delim = left_override;
    }
    if (!right_override.isEmpty()) {
        layout.right_delim = right_override;
    }

    /*
     * Вертикальные линии array: каждая '|' в спецификации задаёт
     * границу перед очередной колонкой. Содержимое {...} (ширина
     * колонки в p{...}) пропускается.
     */
    if (layout.env == QStringLiteral("array")) {
        int columns_seen = 0;
        bool in_braces = false;
        for (const QChar& symbol : layout.column_spec) {
            if (symbol == QLatin1Char('{')) {
                in_braces = true;
            } else if (symbol == QLatin1Char('}')) {
                in_braces = false;
            } else if (!in_braces) {
                if (symbol == QLatin1Char('|')) {
                    layout.vlines.append(columns_seen);
                } else if (symbol == QLatin1Char('c') ||
                           symbol == QLatin1Char('l') ||
                           symbol == QLatin1Char('r') ||
                           symbol == QLatin1Char('p') ||
                           symbol == QLatin1Char('m') ||
                           symbol == QLatin1Char('b') ||
                           symbol == QLatin1Char('X')) {
                    ++columns_seen;
                }
            }
        }
    }

    const QString body = content.mid(name_end + 1);
    const QStringList row_strings = body.split(kMatrixRowSep);

    for (int row_index = 0; row_index < row_strings.size(); ++row_index) {
        QString row_string = row_strings.at(row_index);

        /* Отметка \hline в начале строки и (для последней) в конце. */
        if (row_string.startsWith(kMatrixHline)) {
            row_string.remove(0, 1);
            layout.hlines.append(row_index);
        }
        if (!row_string.isEmpty() && row_string.endsWith(kMatrixHline)) {
            row_string.chop(1);
            layout.hlines.append(row_index + 1);
        }

        std::vector<MatrixCell> row;
        const QStringList cell_strings = row_string.split(kMatrixCellSep);

        for (const QString& cell_string : cell_strings) {
            MatrixCell cell;

            if (!cell_string.trimmed().isEmpty()) {
                cell.document.reset(
                    FractionObject::makePartDocument(
                        cell_string,
                        base_font));
                cell.document->setTextWidth(-1.0);
                cell.size =
                    cell.document->documentLayout()->documentSize();
            }

            row.push_back(std::move(cell));
        }

        layout.rows.push_back(std::move(row));
    }

    if (layout.rows.empty()) {
        return layout;
    }

    const int cols =
        std::max_element(
            layout.rows.begin(),
            layout.rows.end(),
            [](const std::vector<MatrixCell>& a, const std::vector<MatrixCell>& b) {
                return a.size() < b.size();
            })
            ->size();

    for (int c = 0; c < cols; ++c) {
        qreal width = 0.0;
        for (const std::vector<MatrixCell>& row : layout.rows) {
            if (c < static_cast<int>(row.size())) {
                width = qMax(width, row[c].size.width());
            }
        }
        layout.col_widths.append(width);
    }

    for (const std::vector<MatrixCell>& row : layout.rows) {
        qreal height = 0.0;
        for (const MatrixCell& cell : row) {
            height = qMax(height, cell.size.height());
        }
        layout.row_heights.append(height);
    }

    for (qreal width : layout.col_widths) {
        layout.grid_width += width;
    }
    layout.grid_width +=
        kMatrixHPad * qMax(0, cols - 1);

    for (qreal height : layout.row_heights) {
        layout.grid_height += height;
    }
    layout.grid_height +=
        kMatrixVPad *
        qMax(0, static_cast<int>(layout.rows.size()) - 1);

    const QFontMetricsF fm(base_font);

    layout.delim_height = layout.grid_height + 2.0 * kMatrixDelimPad;

    if (!layout.left_delim.isEmpty()) {
        layout.left_width =
            fm.horizontalAdvance(layout.left_delim);
    }
    if (!layout.right_delim.isEmpty()) {
        layout.right_width =
            fm.horizontalAdvance(layout.right_delim);
    }

    layout.total_width = layout.grid_width;
    if (!layout.left_delim.isEmpty()) {
        layout.total_width += layout.left_width + kMatrixDelimGap;
    }
    if (!layout.right_delim.isEmpty()) {
        layout.total_width += layout.right_width + kMatrixDelimGap;
    }

    layout.total_height =
        qMax(layout.grid_height, layout.delim_height);

    return layout;
}

/*
 * Рисует глиф-разделитель, растянутый по высоте height и
 * центрированный по centerY. Растягивается только по вертикали,
 * поэтому толщина штриха горизонтальных частей сохраняется.
 */
void drawScaledGlyph(
    QPainter* painter,
    const QString& glyph,
    const QFont& font,
    qreal x,
    qreal center_y,
    qreal height)
{
    QPainterPath path;
    path.addText(0.0, 0.0, font, glyph);
    const QRectF bbox = path.boundingRect();

    if (bbox.height() <= 0.0) {
        return;
    }

    painter->save();
    painter->translate(x, center_y);
    painter->scale(1.0, height / bbox.height());
    painter->drawText(
        QPointF(0.0, -bbox.center().y()),
        glyph);
    painter->restore();
}

/*
 * Фигурная скобка произвольной высоты.
 *
 * Растягивать обычный глиф "{" по вертикали нельзя: его верхний и
 * нижний загибы и средний выступ вытягиваются пропорционально высоте,
 * и скобка превращается в длинную волнистую линию. Вместо этого
 * рисуем скобку как путь с постоянной толщиной штриха: короткие
 * загибы сверху и снизу, прямые вертикальные участки и выступ
 * посередине. Толщина берётся от размера шрифта и не зависит от
 * высоты.
 */
void drawBraceGlyph(
    QPainter* painter,
    bool mirrored,
    const QFont& font,
    qreal x,
    qreal center_y,
    qreal width,
    qreal height)
{
    if (!painter || width <= 0.0 || height <= 0.0) {
        return;
    }

    const qreal top = center_y - height / 2.0;
    const qreal bottom = center_y + height / 2.0;
    const qreal hook = qMin(width * 0.95, height * 0.22);
    const qreal cusp = qMin(width * 0.95, height * 0.22);

    /*
     * У левой скобки загибы направлены вправо (к содержимому), а
     * средний выступ — влево. У правой всё зеркально.
     */
    const qreal hook_x = mirrored ? x : x + width;
    const qreal stem_x = mirrored ? x + width * 0.38 : x + width * 0.62;
    const qreal tip_x = mirrored ? x + width : x;

    QPainterPath path;
    path.moveTo(hook_x, top);
    path.cubicTo(
        stem_x, top,
        stem_x, top + hook * 0.35,
        stem_x, top + hook);
    path.lineTo(stem_x, center_y - cusp);
    path.cubicTo(
        stem_x, center_y - cusp * 0.45,
        tip_x, center_y - cusp * 0.55,
        tip_x, center_y);
    path.cubicTo(
        tip_x, center_y + cusp * 0.55,
        stem_x, center_y + cusp * 0.45,
        stem_x, center_y + cusp);
    path.lineTo(stem_x, bottom - hook);
    path.cubicTo(
        stem_x, bottom - hook * 0.35,
        stem_x, bottom,
        hook_x, bottom);

    QPen pen = painter->pen();
    pen.setWidthF(qMax(1.2, font.pointSizeF() * 0.1));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);

    painter->save();
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path);
    painter->restore();
}

void drawDelimiterGlyph(
    QPainter* painter,
    const QString& glyph,
    const QFont& font,
    qreal x,
    qreal center_y,
    qreal width,
    qreal height)
{
    if (glyph == QStringLiteral("{") || glyph == QStringLiteral("}")) {
        drawBraceGlyph(
            painter,
            glyph == QStringLiteral("}"),
            font,
            x,
            center_y,
            width,
            height);
        return;
    }

    drawScaledGlyph(painter, glyph, font, x, center_y, height);
}

} // namespace

/*
 * Кэш раскладки матрицы: buildMatrixLayout() создаёт мини-документ
 * для каждой ячейки и парсит её HTML, поэтому результат должен
 * переиспользоваться между intrinsicSize() и drawObject(), а также
 * между перерисовками прокрутки.
 */
static std::shared_ptr<MatrixLayout> matrixLayoutFor(
    const QString& content,
    const QFont& base_font)
{
    static QHash<QString, std::shared_ptr<MatrixLayout>> cache;

    const QString cache_key =
        base_font.key() + QLatin1Char('|') + content;

    const auto it = cache.constFind(cache_key);

    if (it != cache.constEnd()) {
        return it.value();
    }

    std::shared_ptr<MatrixLayout> layout =
        std::make_shared<MatrixLayout>(
            buildMatrixLayout(content, base_font));

    if (cache.size() >= 1024) {
        cache.clear();
    }

    cache.insert(cache_key, layout);
    return layout;
}

QSizeF MatrixObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString content =
        format.property(kMathContentProperty).toString();

    const QFont base_font = mathBaseFont(format, document);

    const std::shared_ptr<MatrixLayout> layout_ptr =
        matrixLayoutFor(content, base_font);
    const MatrixLayout& layout = *layout_ptr;

    if (layout.rows.empty()) {
        return QSizeF(0.0, 0.0);
    }

    /*
     * Матрица центрируется на математической оси: половина
     * высоты над ней, половина под ней.
     */
    const QFontMetricsF fm(base_font);
    const qreal math_axis = fm.xHeight() * 0.5;

    const qreal height = middleAlignedHeight(
        layout.total_height / 2.0 + math_axis,
        qMax(0.0, layout.total_height / 2.0 - math_axis),
        base_font);

    return QSizeF(layout.total_width, height);
}

void MatrixObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString content =
        format.property(kMathContentProperty).toString();

    const QFont base_font = mathBaseFont(format, document);

    const QString cache_key =
        QStringLiteral("matrix|")
        + base_font.key()
        + QLatin1Char('|')
        + content;

    drawCachedMath(
        painter,
        rect,
        cache_key,
        [&](QPainter& p, const QRectF& r) {
            const std::shared_ptr<MatrixLayout> layout_ptr =
                matrixLayoutFor(content, base_font);
            const MatrixLayout& layout = *layout_ptr;

            if (layout.rows.empty()) {
                return;
            }

            const QFontMetricsF fm(base_font);
            const qreal math_axis = fm.xHeight() * 0.5;
            const qreal baseline = middleAlignedBaseline(r, base_font);
            const qreal center_y = baseline - math_axis;
            const qreal grid_top = center_y - layout.grid_height / 2.0;

            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(p.pen().color(), 1.2));

            qreal x = r.left();

            if (!layout.left_delim.isEmpty()) {
                drawDelimiterGlyph(
                    &p,
                    layout.left_delim,
                    base_font,
                    x,
                    center_y,
                    layout.left_width,
                    layout.delim_height);
                x += layout.left_width + kMatrixDelimGap;
            }

            const qreal grid_left = x;
            const int cols = static_cast<int>(layout.col_widths.size());

            /*
             * Линии array (\hline и вертикальные из c|c) рисуются под
             * ячейками, как в TeX.
             */
            for (int boundary : layout.vlines) {
                qreal line_x = grid_left;
                if (boundary == cols) {
                    line_x = grid_left + layout.grid_width;
                } else if (boundary > 0 && boundary < cols) {
                    for (int c = 0; c < boundary; ++c) {
                        line_x += layout.col_widths.at(c);
                    }
                    line_x += kMatrixHPad * (boundary - 1) + kMatrixHPad / 2.0;
                }
                p.drawLine(
                    QPointF(line_x, grid_top),
                    QPointF(line_x, grid_top + layout.grid_height));
            }

            const int row_count = static_cast<int>(layout.rows.size());
            for (int line_row : layout.hlines) {
                qreal line_y = grid_top + layout.grid_height;
                if (line_row == 0) {
                    line_y = grid_top;
                } else if (line_row > 0 && line_row < row_count) {
                    line_y = grid_top;
                    for (int row = 0; row < line_row; ++row) {
                        line_y += layout.row_heights.at(row) + kMatrixVPad;
                    }
                    line_y -= kMatrixVPad / 2.0;
                }
                p.drawLine(
                    QPointF(grid_left, line_y),
                    QPointF(grid_left + layout.grid_width, line_y));
            }

            qreal row_y = grid_top;
            for (int row_index = 0;
                 row_index < static_cast<int>(layout.rows.size());
                 ++row_index) {
                const std::vector<MatrixCell>& row = layout.rows[row_index];
                const qreal row_height = layout.row_heights.at(row_index);

                qreal cell_x = x;
                for (int c = 0; c < static_cast<int>(row.size()); ++c) {
                    const MatrixCell& cell = row[c];

                    if (cell.document) {
                        p.save();
                        p.translate(
                            cell_x
                                + (layout.col_widths.at(c) - cell.size.width())
                                      / 2.0,
                            row_y
                                + (row_height - cell.size.height()) / 2.0);
                        FractionObject::paintDocument(
                            &p,
                            cell.document.get());
                        p.restore();
                    }

                    cell_x += layout.col_widths.at(c) + kMatrixHPad;
                }

                row_y += row_height + kMatrixVPad;
            }

            if (!layout.right_delim.isEmpty()) {
                drawDelimiterGlyph(
                    &p,
                    layout.right_delim,
                    base_font,
                    r.right() - layout.right_width,
                    center_y,
                    layout.right_width,
                    layout.delim_height);
            }

            p.restore();
        });
}

namespace MarkdownMathObjects
{
    void registerHandlers(QTextDocument* document)
    {
        if (!document || !document->documentLayout()) {
            return;
        }

        document->documentLayout()->registerHandler(
            kFracObjectType,
            FractionObject::instance());

        document->documentLayout()->registerHandler(
            kSqrtObjectType,
            SqrtObject::instance());

        document->documentLayout()->registerHandler(
            kHatObjectType,
            HatObject::instance());

        document->documentLayout()->registerHandler(
            kOpObjectType,
            OperatorObject::instance());

        document->documentLayout()->registerHandler(
            kOverlineObjectType,
            OverlineObject::instance());

        document->documentLayout()->registerHandler(
            kMatrixObjectType,
            MatrixObject::instance());
    }

    void installObjects(QTextDocument* document)
    {
        if (!document) {
            return;
        }

        const QString plain = document->toPlainText();

        if (plain.isEmpty()) {
            return;
        }

        enum MathType {
            FracType = 0,
            SqrtType = 1,
            HatType = 2,
            OpType = 3,
            OverlineType = 4,
            MatrixType = 5
        };

        struct MathNode {
            int type = FracType;
            int begin = -1;
            int sep = -1;
            int end = -1;
        };

        QList<MathNode> roots;

        int depth = 0;
        int current_begin = -1;
        int current_sep = -1;
        int current_type = FracType;
        int frac_depth = 0;

        for (int i = 0; i < plain.size(); ++i) {
            const QChar symbol = plain.at(i);

            const bool is_open =
                symbol == kFracBegin ||
                symbol == kSqrtBegin ||
                symbol == kHatBegin ||
                symbol == kOpBegin ||
                symbol == kOverlineBegin ||
                symbol == kMatrixBegin;

            const bool is_close =
                symbol == kFracEnd ||
                symbol == kSqrtEnd ||
                symbol == kHatEnd ||
                symbol == kOpEnd ||
                symbol == kOverlineEnd ||
                symbol == kMatrixEnd;

            if (is_open) {
                if (depth == 0) {
                    current_begin = i;
                    current_sep = -1;
                    current_type =
                        symbol == kFracBegin
                            ? FracType
                            : (symbol == kSqrtBegin
                                   ? SqrtType
                                   : (symbol == kHatBegin
                                          ? HatType
                                          : (symbol == kOverlineBegin
                                                 ? OverlineType
                                                 : (symbol == kMatrixBegin
                                                        ? MatrixType
                                                        : OpType))));
                    frac_depth = 0;
                }

                if (symbol == kFracBegin) {
                    ++frac_depth;
                }

                ++depth;
                continue;
            }

            if (is_close) {
                --depth;

                if (symbol == kFracEnd) {
                    --frac_depth;
                }

                if (depth == 0 &&
                    current_begin >= 0) {
                    MathNode node;
                    node.type = current_type;
                    node.begin = current_begin;
                    node.sep = current_sep;
                    node.end = i;
                    roots.append(node);

                    current_begin = -1;
                    current_sep = -1;
                }

                continue;
            }

            if (symbol == kFracSep &&
                depth == 1 &&
                frac_depth == 1 &&
                current_sep < 0) {
                current_sep = i;
            }
        }

        if (roots.isEmpty()) {
            return;
        }

        QTextCursor cursor(document);

        // Замена справа налево, чтобы позиции предыдущих
        // корневых диапазонов не сбивались.
        for (int r = roots.size() - 1; r >= 0; --r) {
            const MathNode& node = roots.at(r);

            QFont base_font;
            {
                QTextCursor probe(document);
                probe.setPosition(node.begin);
                base_font = probe.charFormat().font();
            }

            if (base_font.pointSizeF() <= 0.0 &&
                base_font.pixelSize() <= 0) {
                base_font = document->defaultFont();
            }

            QTextCharFormat object_format;
            object_format.setFont(base_font);

            if (node.type == FracType &&
                node.sep > node.begin) {
                const QString num =
                    extractHtmlFragment(
                        document,
                        node.begin + 1,
                        node.sep - 1);

                const QString den =
                    extractHtmlFragment(
                        document,
                        node.sep + 1,
                        node.end - 1);

                /*
                 * Вложенная дробь целиком помещается над базовой
                 * линией (descent == 0), поэтому AlignMiddle ей не
                 * нужен: он добавил бы лишний descent. Простым
                 * дробям он нужен, чтобы свисающий знаменатель
                 * входил в строку и перерисовывался при прокрутке.
                 */
                if (!containsNestedMath(num) &&
                    !containsNestedMath(den)) {
                    object_format.setVerticalAlignment(
                        QTextCharFormat::AlignMiddle);
                }

                object_format.setObjectType(kFracObjectType);
                object_format.setProperty(
                    kFracNumProperty,
                    num);
                object_format.setProperty(
                    kFracDenProperty,
                    den);
            } else if (node.type == SqrtType) {
                const QString radicand =
                    extractHtmlFragment(
                        document,
                        node.begin + 1,
                        node.end - 1);

                object_format.setVerticalAlignment(
                    QTextCharFormat::AlignMiddle);
                object_format.setObjectType(kSqrtObjectType);
                object_format.setProperty(
                    kMathContentProperty,
                    radicand);
            } else if (node.type == HatType) {
                const QString argument =
                    extractHtmlFragment(
                        document,
                        node.begin + 1,
                        node.end - 1);

                object_format.setVerticalAlignment(
                    QTextCharFormat::AlignMiddle);
                object_format.setObjectType(kHatObjectType);
                object_format.setProperty(
                    kMathContentProperty,
                    argument);
            } else if (node.type == OverlineType) {
                const QString argument =
                    extractHtmlFragment(
                        document,
                        node.begin + 1,
                        node.end - 1);

                object_format.setVerticalAlignment(
                    QTextCharFormat::AlignMiddle);
                object_format.setObjectType(kOverlineObjectType);
                object_format.setProperty(
                    kMathContentProperty,
                    argument);
            } else if (node.type == MatrixType) {
                /*
                 * Всё содержимое (имя окружения, ячейки, PUA-разделители
                 * строк и ячеек) передаётся объекту как есть: MatrixObject
                 * разбирает его сам в buildMatrixLayout().
                 */
                const QString matrix_content =
                    extractHtmlFragment(
                        document,
                        node.begin + 1,
                        node.end - 1);

                object_format.setVerticalAlignment(
                    QTextCharFormat::AlignMiddle);
                object_format.setObjectType(kMatrixObjectType);
                object_format.setProperty(
                    kMathContentProperty,
                    matrix_content);
            } else if (node.type == OpType) {
                const QString symbol =
                    plain.mid(
                        node.begin + 1,
                        node.end - node.begin - 1);

                /*
                 * Операторы не выше строки, поэтому им нужен обычный
                 * AlignBaseline: rect.bottom() тогда точно равен
                 * baseline, и math axis считается от него.
                 */
                object_format.setVerticalAlignment(
                    QTextCharFormat::AlignBaseline);
                object_format.setObjectType(kOpObjectType);
                object_format.setProperty(
                    kMathContentProperty,
                    symbol);
            } else {
                continue;
            }

            cursor.setPosition(node.begin);
            cursor.setPosition(
                node.end + 1,
                QTextCursor::KeepAnchor);

            cursor.insertText(
                QString(QChar(QChar::ObjectReplacementCharacter)),
                object_format);
        }
    }
}

