#include "MarkdownMathObjects.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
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

#include <algorithm>
#include <memory>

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

static const int kSqrtObjectType = QTextFormat::UserObject + 2;
static const int kHatObjectType = QTextFormat::UserObject + 3;
static const int kOpObjectType = QTextFormat::UserObject + 5;
/*
 * UserObject + 4 занят MarkdownSvgObject. Регистрация SVG-обработчика
 * идёт после math-обработчиков и перекрыла бы тип + 4, поэтому
 * \overline использует следующий свободный тип.
 */
static const int kOverlineObjectType = QTextFormat::UserObject + 6;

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

    const int start = html.indexOf(start_marker);
    const int end = html.indexOf(end_marker);

    if (start >= 0 && end > start) {
        return html.mid(
            start + start_marker.size(),
            end - start - start_marker.size());
    }

    return html;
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

    const QSizeF num_size = measurePart(num, format);
    const QSizeF den_size = measurePart(den, format);

    QFont base_font = format.toCharFormat().font();

    if (base_font.pointSizeF() <= 0.0 &&
        base_font.pixelSize() <= 0 &&
        document) {
        base_font = document->defaultFont();
    }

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

    const QFont part_font = FractionObject::partFont(base_font);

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
        ? middleAlignedBaseline(rect, base_font)
        : rect.bottom();

    const qreal bar_y = baseline - geom.bar_offset;
    const qreal num_top =
        bar_y - kFracBarGap - num_size.height();
    const qreal den_top = bar_y + kFracBarGap;

    painter->save();
    painter->setPen(painter->pen().color());

    // Числитель по центру.
    painter->save();
    painter->translate(
        rect.left() + (rect.width() - num_size.width()) / 2.0,
        num_top);
    FractionObject::paintDocument(
        painter,
        num_document.get());
    painter->restore();

    // Знаменатель по центру.
    painter->save();
    painter->translate(
        rect.left() + (rect.width() - den_size.width()) / 2.0,
        den_top);
    FractionObject::paintDocument(
        painter,
        den_document.get());
    painter->restore();

    // Горизонтальная черта между числителем и знаменателем.
    const qreal bar_half =
        qMax(num_size.width(), den_size.width()) / 2.0;

    painter->drawLine(
        QLineF(
            rect.center().x() - bar_half,
            bar_y,
            rect.center().x() + bar_half,
            bar_y));

    painter->restore();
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

    const QSizeF content = measureMathPart(
        html,
        format,
        document);

    const qreal ascent =
        measureMathPartAscent(html, format, document);

    const QFont base_font =
        mathBaseFont(format, document);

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

    std::unique_ptr<QTextDocument> content_document(
        FractionObject::makePartDocument(
            content_html,
            base_font));

    content_document->setTextWidth(-1.0);

    const QSizeF content =
        content_document->documentLayout()->documentSize();

    const qreal radical_x = rect.left();
    const qreal radicand_x =
        rect.left() + kRadicalWidth;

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
        middleAlignedBaseline(rect, base_font);

    const qreal content_top_y = baseline - ascent;
    const qreal vinculum_y = content_top_y - kVinculumGap;
    const qreal baseline_y = baseline;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(
        QPen(painter->pen().color(), 1.2));

    // Radicand.
    painter->save();
    painter->translate(
        radicand_x,
        content_top_y);
    FractionObject::paintDocument(
        painter,
        content_document.get());
    painter->restore();

    // Vinculum (горизонтальная черта над всем подкоренным).
    painter->drawLine(
        QLineF(
            radicand_x,
            vinculum_y,
            rect.right(),
            vinculum_y));

    // Radical: короткая ножка вниз + длинная диагональ вверх.
    painter->drawLine(
        QLineF(
            radical_x,
            baseline_y - kRadicalWidth * 0.6,
            radical_x + kRadicalWidth * 0.32,
            baseline_y));

    painter->drawLine(
        QLineF(
            radical_x + kRadicalWidth * 0.32,
            baseline_y,
            radicand_x,
            vinculum_y));

    painter->restore();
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
    const QSizeF content = measureMathPart(
        format.property(kMathContentProperty).toString(),
        format,
        document);

    const QFont base_font =
        mathBaseFont(format, document);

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

    const QFontMetrics part_fm(base_font);

    std::unique_ptr<QTextDocument> content_document(
        FractionObject::makePartDocument(
            content_html,
            base_font));

    content_document->setTextWidth(-1.0);

    const QSizeF content =
        content_document->documentLayout()->documentSize();

    const qreal content_x =
        rect.left() +
        (rect.width() - kRightPad - content.width()) / 2.0;

    /*
     * Baseline аргумента сажаем на базовую линию строки, чтобы H
     * не всплывал над остальной формулой.
     */
    const qreal baseline_y =
        middleAlignedBaseline(rect, base_font);
    const qreal content_top_y =
        baseline_y - part_fm.ascent();

    // Основание крыши — вплотную над капительными буквами аргумента
    // (cap height), а не над ascent шрифта, иначе шапка сидит
    // слишком высоко над буквой.
    const qreal hat_base_y =
        baseline_y - part_fm.capHeight() - kHatGap;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Argument.
    painter->save();
    painter->translate(
        content_x,
        content_top_y);
    FractionObject::paintDocument(
        painter,
        content_document.get());
    painter->restore();

    // Circumflex (крыша) по центру над аргументом.
    const qreal cx =
        rect.left() +
        (rect.width() - kRightPad) / 2.0;

    painter->setPen(
        QPen(painter->pen().color(), 1.2));

    painter->drawLine(
        QLineF(
            cx - kHatWidth / 2.0,
            hat_base_y,
            cx,
            hat_base_y - kHatHeight));

    painter->drawLine(
        QLineF(
            cx,
            hat_base_y - kHatHeight,
            cx + kHatWidth / 2.0,
            hat_base_y));

    painter->restore();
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

    const QSizeF content = measureMathPart(
        html,
        format,
        document);

    const qreal ascent =
        measureMathPartAscent(html, format, document);

    const QFont base_font =
        mathBaseFont(format, document);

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
        middleAlignedBaseline(rect, base_font);
    const qreal content_top_y = baseline_y - ascent;

    // Черта привязана к cap height аргумента, а не к ascent шрифта:
    // иначе она висит заметно выше заглавных букв.
    const QFontMetricsF fm(base_font);
    const qreal line_y =
        baseline_y - fm.capHeight() - kOverlineGap;

    painter->save();

    // Аргумент.
    painter->save();
    painter->translate(rect.left(), content_top_y);
    FractionObject::paintDocument(
        painter,
        content_document.get());
    painter->restore();

    // Черта по всей ширине аргумента.
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(
        QPen(painter->pen().color(), 1.2));

    painter->drawLine(
        QLineF(
            rect.left(),
            line_y,
            rect.left() + content.width(),
            line_y));

    painter->restore();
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

    const QFont base_font =
        operatorBaseFont(format, document);

    const QFontMetricsF fm(base_font);

    if (symbol.isEmpty()) {
        return QSizeF(0.0, 0.0);
    }

    QPainterPath glyph_path;
    glyph_path.addText(0.0, 0.0, base_font, symbol);
    const QRectF glyph = glyph_path.boundingRect();

    const qreal math_axis = fm.xHeight() * 0.5;
    const qreal half_height =
        (glyph.bottom() - glyph.top()) / 2.0;

    const qreal max_up = math_axis + half_height;
    const qreal max_down = half_height - math_axis;
    const qreal height = middleAlignedHeight(
        max_up,
        max_down,
        base_font);

    return QSizeF(
        fm.horizontalAdvance(symbol),
        height);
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

    const QFontMetricsF fm(base_font);

    QPainterPath glyph_path;
    glyph_path.addText(0.0, 0.0, base_font, symbol);

    const QRectF glyph = glyph_path.boundingRect();

    const qreal math_axis = fm.xHeight() * 0.5;
    const qreal baseline =
        middleAlignedBaseline(rect, base_font);
    const qreal baseline_y =
        baseline - math_axis - glyph.center().y();

    painter->save();
    painter->setFont(base_font);
    painter->drawText(
        QPointF(rect.left(), baseline_y),
        symbol);
    painter->restore();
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
            OverlineType = 4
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
                symbol == kOverlineBegin;

            const bool is_close =
                symbol == kFracEnd ||
                symbol == kSqrtEnd ||
                symbol == kHatEnd ||
                symbol == kOpEnd ||
                symbol == kOverlineEnd;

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
                                                 : OpType)));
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
            } else if (node.type == OpType) {
                const QString symbol =
                    plain.mid(
                        node.begin + 1,
                        node.end - node.begin - 1);

                object_format.setVerticalAlignment(
                    QTextCharFormat::AlignMiddle);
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

