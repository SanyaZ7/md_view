#include "MarkdownMathObjects.h"

#include "MathSupport.h"
#include "MatrixLayout.h"

#include <QFontMetrics>
#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextFormat>
#include <QTextFragment>

namespace {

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
 * Вертикальные границы части дроби. ascent берётся из раскладки
 * мини-документа, а descent считается по фактическому содержимому
 * (а не по высоте строки): высокие inline-объекты (\sqrt, \hat,
 * \overline) при AlignMiddle получают симметричный пустой descent,
 * который иначе раздвигает числитель и знаменатель.
 */
struct PartBox {
    qreal width = 0.0;
    qreal ascent = 0.0;
    qreal descent = 0.0;
};

qreal visualDescent(const QString& html, const QFont& font, qreal gap);
PartBox measureFractionPart(const QString& html, const QFont& font, qreal gap);

FracGeom fractionGeometry(const QString& num, const QString& den, const PartBox& num_box, const PartBox& den_box, const QFont& base_font, qreal gap)
{
    FracGeom geom;

    if (math::containsNestedMath(num) || math::containsNestedMath(den)) {
        /*
         * Вложенная часть высокая, поэтому знаменатель ставится низом
         * на базовую линию (descent == 0). Зазоры считаются от
         * визуальных границ частей, а не от полной высоты мини-документа.
         */
        geom.bar_offset = den_box.ascent + den_box.descent + gap;
        geom.height = geom.bar_offset + num_box.ascent + num_box.descent + gap;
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
        geom.height = math_axis + gap + num_box.ascent + num_box.descent;
        geom.descent = gap + den_box.ascent + den_box.descent - math_axis;
    }

    return geom;
}

PartBox measureFractionPart(const QString& html, const QFont& font, qreal gap)
{
    const math::PartMetrics metrics = math::measurePart(html, font);

    PartBox box;
    box.width = metrics.size.width();
    box.ascent = metrics.ascent;
    box.descent = visualDescent(html, font, gap);

    return box;
}

/*
 * Фактический выступ мини-документа под базовую линию. Для обычного
 * текста это descent шрифта; для inline-объектов учитывается низ их
 * содержимого, а не завышенный (симметричный) descent их rect.
 */
qreal visualDescent(const QString& html, const QFont& font, qreal gap)
{
    qreal descent = QFontMetricsF(font).descent();

    std::unique_ptr<QTextDocument> document(math::minidoc::create(html, font));
    document->setTextWidth(-1.0);

    const int sqrt_type = math::objectTypeId(math::Kind::Sqrt);
    const int hat_type = math::objectTypeId(math::Kind::Hat);
    const int overline_type = math::objectTypeId(math::Kind::Overline);
    const int frac_type = math::objectTypeId(math::Kind::Frac);

    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();

            if (!fragment.isValid()) {
                continue;
            }

            const QTextCharFormat format = fragment.charFormat();
            const int type = format.objectType();

            if (type == QTextFormat::NoObject) {
                continue;
            }

            if (type == sqrt_type || type == hat_type || type == overline_type) {
                const QString content = format.property(math::prop::Content).toString();

                descent = qMax(descent, visualDescent(content, font, gap));
            } else if (type == frac_type) {
                const QString num = format.property(math::prop::FracNum).toString();
                const QString den = format.property(math::prop::FracDen).toString();

                const PartBox num_box = measureFractionPart(num, font, gap);
                const PartBox den_box = measureFractionPart(den, font, gap);

                const FracGeom geom = fractionGeometry(num, den, num_box, den_box, font, gap);

                descent = qMax(descent, geom.descent);
            }
        }
    }

    return descent;
}

} // namespace

FractionObject::FractionObject() = default;

SqrtObject::SqrtObject() = default;

HatObject::HatObject() = default;

OverlineObject::OverlineObject() = default;

OperatorObject::OperatorObject() = default;

MatrixObject::MatrixObject() = default;

FractionObject* FractionObject::instance()
{
    // Единый экземпляр на всё приложение: его можно регистрировать
    // одновременно в основном и во вложенных мини-документах дробей.
    static FractionObject object;
    return &object;
}

QSizeF FractionObject::intrinsicSize(QTextDocument* document, int, const QTextFormat& format)
{
    const QString num = format.property(math::prop::FracNum).toString();
    const QString den = format.property(math::prop::FracDen).toString();

    QFont base_font = math::resolveBaseFont(format, document);

    const QString cache_key = QStringLiteral("frac-size|") + base_font.key() + QLatin1Char('|') + (math::isMiddleAligned(format) ? QLatin1Char('1') : QLatin1Char('0')) + QLatin1Char('|') + num + QLatin1Char('|') + den;

    return math::cachedSize(cache_key, [&]() -> QSizeF {
        const QFont part_font = math::minidoc::scaledFont(base_font, 0.9);

        const PartBox num_box = measureFractionPart(num, part_font, kFracBarGap);
        const PartBox den_box = measureFractionPart(den, part_font, kFracBarGap);

        const FracGeom geom = fractionGeometry(num, den, num_box, den_box, base_font, kFracBarGap);

        const qreal width = qMax(num_box.width, den_box.width) + kFracHPad * 2.0;

        const qreal height = math::isMiddleAligned(format)
            ? math::middleAlignedHeight(geom.height, geom.descent, base_font)
            : geom.height;

        return QSizeF(width, height);
    });
}

void FractionObject::drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int, const QTextFormat& format)
{
    const QString num = format.property(math::prop::FracNum).toString();
    const QString den = format.property(math::prop::FracDen).toString();

    QFont base_font = math::resolveBaseFont(format, document);

    const QString cache_key = QStringLiteral("frac|") + base_font.key() + QLatin1Char('|') + num + QLatin1Char('|') + den;

    math::drawCached(painter, rect, cache_key, [&](QPainter& p, const QRectF& r) {
        const QFont part_font = math::minidoc::scaledFont(base_font, 0.9);

        std::unique_ptr<QTextDocument> num_document(math::minidoc::create(num, part_font));
        std::unique_ptr<QTextDocument> den_document(math::minidoc::create(den, part_font));

        num_document->setTextWidth(-1.0);
        den_document->setTextWidth(-1.0);

        const PartBox num_box = measureFractionPart(num, part_font, kFracBarGap);
        const PartBox den_box = measureFractionPart(den, part_font, kFracBarGap);

        /*
         * Геометрия дроби берётся из fractionGeometry() — того же
         * расчёта, что и в intrinsicSize(), поэтому измерение и
         * отрисовка не разъезжаются. Части позиционируются по их
         * базовым линиям: зазор до черты отсчитывается от визуальных
         * ascent/descent, а не от полной высоты мини-документа.
         */
        const FracGeom geom = fractionGeometry(num, den, num_box, den_box, base_font, kFracBarGap);

        const qreal baseline = math::isMiddleAligned(format) ? math::middleAlignedBaseline(r, base_font) : r.bottom();
        const qreal bar_y = baseline - geom.bar_offset;
        const qreal num_baseline = bar_y - kFracBarGap - num_box.descent;
        const qreal num_top = num_baseline - num_box.ascent;
        const qreal den_baseline = bar_y + kFracBarGap + den_box.ascent;
        const qreal den_top = den_baseline - den_box.ascent;

        p.save();
        p.setPen(p.pen().color());

        // Числитель по центру.
        p.save();
        p.translate(r.left() + (r.width() - num_box.width) / 2.0, num_top);
        math::minidoc::paint(&p, num_document.get());
        p.restore();

        // Знаменатель по центру.
        p.save();
        p.translate(r.left() + (r.width() - den_box.width) / 2.0, den_top);
        math::minidoc::paint(&p, den_document.get());
        p.restore();

        // Горизонтальная черта между числителем и знаменателем.
        const qreal bar_half = qMax(num_box.width, den_box.width) / 2.0;
        p.drawLine(QLineF(r.center().x() - bar_half, bar_y, r.center().x() + bar_half, bar_y));

        p.restore();
    });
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

QSizeF SqrtObject::intrinsicSize(QTextDocument* document, int, const QTextFormat& format)
{
    const QString html = format.property(math::prop::Content).toString();
    const QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("sqrt-size|") + base_font.key() + QLatin1Char('|') + html;

    return math::cachedSize(cache_key, [&]() -> QSizeF {
        const math::PartMetrics metrics = math::measurePart(html, base_font);
        const qreal width = kRadicalWidth + metrics.size.width() + kRightPad;

        // Базовая линия radicand'а ставится на базовую линию строки,
        // поэтому над ней нужно ровно ascent + зазор под винкулум.
        // Descent (хвосты букв) теперь входит в descent inline-объекта,
        // чтобы строка и её перерисовка учитывали свисающую часть.
        const qreal max_up = metrics.ascent + kVinculumGap;
        const qreal max_down = metrics.size.height() - metrics.ascent;
        const qreal height = math::middleAlignedHeight(max_up, max_down, base_font);

        return QSizeF(width, height);
    });
}

void SqrtObject::drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int, const QTextFormat& format)
{
    const QString content_html = format.property(math::prop::Content).toString();
    QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("sqrt|") + base_font.key() + QLatin1Char('|') + content_html;

    math::drawCached(painter, rect, cache_key, [&](QPainter& p, const QRectF& r) {
        std::unique_ptr<QTextDocument> content_document(math::minidoc::create(content_html, base_font));
        content_document->setTextWidth(-1.0);

        const QSizeF content = content_document->documentLayout()->documentSize();
        const qreal radical_x = r.left();
        const qreal radicand_x = r.left() + kRadicalWidth;

        /*
         * Базовая линия radicand'а должна совпадать с базовой линией
         * строки, как у обычного текста и у \hat. Раньше низ документа
         * (вместе с descent, например хвостом g) прижимался к низу
         * rect, и весь radicand всплывал на величину descent
         * относительно соседнего текста.
         */
        const qreal ascent = math::measurePart(content_html, base_font).ascent;
        const qreal baseline = math::middleAlignedBaseline(r, base_font);
        const qreal content_top_y = baseline - ascent;
        const qreal vinculum_y = content_top_y - kVinculumGap;
        const qreal baseline_y = baseline;

        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(p.pen().color(), 1.2));

        // Radicand.
        p.save();
        p.translate(radicand_x, content_top_y);
        math::minidoc::paint(&p, content_document.get());
        p.restore();

        // Vinculum (горизонтальная черта над всем подкоренным).
        p.drawLine(QLineF(radicand_x, vinculum_y, r.right(), vinculum_y));

        // Radical: короткая ножка вниз + длинная диагональ вверх.
        p.drawLine(QLineF(radical_x, baseline_y - kRadicalWidth * 0.6, radical_x + kRadicalWidth * 0.32, baseline_y));
        p.drawLine(QLineF(radical_x + kRadicalWidth * 0.32, baseline_y, radicand_x, vinculum_y));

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

QSizeF HatObject::intrinsicSize(QTextDocument* document, int, const QTextFormat& format)
{
    const QString html = format.property(math::prop::Content).toString();
    const QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("hat-size|") + base_font.key() + QLatin1Char('|') + html;

    return math::cachedSize(cache_key, [&]() -> QSizeF {
        const math::PartMetrics metrics = math::measurePart(html, base_font);
        const QFontMetrics part_fm(base_font);
        const qreal width = qMax(metrics.size.width(), static_cast<qreal>(kHatWidth));

        // Верх крыши и ascent аргумента — над базовой линией, хвосты
        // аргумента (descent) — под ней.
        const qreal max_up = qMax(static_cast<qreal>(part_fm.ascent()), static_cast<qreal>(part_fm.capHeight()) + kHatGap + kHatHeight);
        const qreal max_down = metrics.size.height() - part_fm.ascent();
        const qreal height = math::middleAlignedHeight(max_up, max_down, base_font);

        return QSizeF(width + kRightPad, height);
    });
}

void HatObject::drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int, const QTextFormat& format)
{
    const QString content_html = format.property(math::prop::Content).toString();
    QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("hat|") + base_font.key() + QLatin1Char('|') + content_html;

    math::drawCached(painter, rect, cache_key, [&](QPainter& p, const QRectF& r) {
        const QFontMetrics part_fm(base_font);
        std::unique_ptr<QTextDocument> content_document(math::minidoc::create(content_html, base_font));
        content_document->setTextWidth(-1.0);

        const QSizeF content = content_document->documentLayout()->documentSize();
        const qreal content_x = r.left() + (r.width() - kRightPad - content.width()) / 2.0;

        /*
         * Baseline аргумента сажаем на базовую линию строки, чтобы H
         * не всплывал над остальной формулой.
         */
        const qreal baseline_y = math::middleAlignedBaseline(r, base_font);
        const qreal content_top_y = baseline_y - part_fm.ascent();

        // Основание крыши — вплотную над капительными буквами аргумента
        // (cap height), а не над ascent шрифта, иначе шапка сидит
        // слишком высоко над буквой.
        const qreal hat_base_y = baseline_y - part_fm.capHeight() - kHatGap;

        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);

        // Argument.
        p.save();
        p.translate(content_x, content_top_y);
        math::minidoc::paint(&p, content_document.get());
        p.restore();

        // Circumflex (крыша) по центру над аргументом.
        const qreal cx = r.left() + (r.width() - kRightPad) / 2.0;
        p.setPen(QPen(p.pen().color(), 1.2));
        p.drawLine(QLineF(cx - kHatWidth / 2.0, hat_base_y, cx, hat_base_y - kHatHeight));
        p.drawLine(QLineF(cx, hat_base_y - kHatHeight, cx + kHatWidth / 2.0, hat_base_y));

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

QSizeF OverlineObject::intrinsicSize(QTextDocument* document, int, const QTextFormat& format)
{
    const QString html = format.property(math::prop::Content).toString();
    const QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("overline-size|") + base_font.key() + QLatin1Char('|') + html;

    return math::cachedSize(cache_key, [&]() -> QSizeF {
        const math::PartMetrics metrics = math::measurePart(html, base_font);
        const qreal width = qMax(metrics.size.width(), static_cast<qreal>(1.0)) + kRightPad;

        // Над базовой линией: ascent аргумента + зазор + толщина черты.
        const qreal max_up = metrics.ascent + kOverlineGap + 1.0;
        const qreal max_down = metrics.size.height() - metrics.ascent;
        const qreal height = math::middleAlignedHeight(max_up, max_down, base_font);

        return QSizeF(width, height);
    });
}

void OverlineObject::drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int, const QTextFormat& format)
{
    const QString content_html = format.property(math::prop::Content).toString();
    QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("overline|") + base_font.key() + QLatin1Char('|') + content_html;

    math::drawCached(painter, rect, cache_key, [&](QPainter& p, const QRectF& r) {
        std::unique_ptr<QTextDocument> content_document(math::minidoc::create(content_html, base_font));
        content_document->setTextWidth(-1.0);

        const QSizeF content = content_document->documentLayout()->documentSize();
        const qreal ascent = math::measurePart(content_html, base_font).ascent;
        const qreal baseline_y = math::middleAlignedBaseline(r, base_font);
        const qreal content_top_y = baseline_y - ascent;

        // Черта привязана к cap height аргумента, а не к ascent шрифта:
        // иначе она висит заметно выше заглавных букв.
        const QFontMetricsF fm(base_font);
        const qreal line_y = baseline_y - fm.capHeight() - kOverlineGap;

        p.save();

        // Аргумент.
        p.save();
        p.translate(r.left(), content_top_y);
        math::minidoc::paint(&p, content_document.get());
        p.restore();

        // Черта по всей ширине аргумента.
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(p.pen().color(), 1.2));
        p.drawLine(QLineF(r.left(), line_y, r.left() + content.width(), line_y));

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

QSizeF OperatorObject::intrinsicSize(QTextDocument* document, int, const QTextFormat& format)
{
    const QString symbol = format.property(math::prop::Content).toString();

    if (symbol.isEmpty()) {
        return QSizeF(0.0, 0.0);
    }

    const QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("op-size|") + base_font.key() + QLatin1Char('|') + symbol;

    return math::cachedSize(cache_key, [&]() -> QSizeF {
        const QFontMetricsF fm(base_font);

        QPainterPath glyph_path;
        glyph_path.addText(0.0, 0.0, base_font, symbol);
        const QRectF glyph = glyph_path.boundingRect();

        const qreal math_axis = fm.xHeight() * 0.5;
        const qreal half_height = (glyph.bottom() - glyph.top()) / 2.0;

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

        return QSizeF(fm.horizontalAdvance(symbol), height);
    });
}

void OperatorObject::drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int, const QTextFormat& format)
{
    const QString symbol = format.property(math::prop::Content).toString();

    if (symbol.isEmpty()) {
        return;
    }

    const QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("op|") + base_font.key() + QLatin1Char('|') + symbol;

    math::drawCached(painter, rect, cache_key, [&](QPainter& p, const QRectF& r) {
        const QFontMetricsF fm(base_font);

        QPainterPath glyph_path;
        glyph_path.addText(0.0, 0.0, base_font, symbol);
        const QRectF glyph = glyph_path.boundingRect();

        const qreal math_axis = fm.xHeight() * 0.5;
        const qreal baseline = r.bottom();
        const qreal baseline_y = baseline - math_axis - glyph.center().y();

        p.save();
        p.setFont(base_font);
        p.drawText(QPointF(r.left(), baseline_y), symbol);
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

QSizeF MatrixObject::intrinsicSize(QTextDocument* document, int, const QTextFormat& format)
{
    const QString content = format.property(math::prop::Content).toString();
    const QFont base_font = math::resolveBaseFont(format, document);
    const std::shared_ptr<const math::matrix::MatrixLayout> layout_ptr = math::matrix::layoutFor(content, base_font);
    const math::matrix::MatrixLayout& layout = *layout_ptr;

    if (layout.rows.empty()) {
        return QSizeF(0.0, 0.0);
    }

    /*
     * Матрица центрируется на математической оси: половина
     * высоты над ней, половина под ней.
     */
    const QFontMetricsF fm(base_font);
    const qreal math_axis = fm.xHeight() * 0.5;
    const qreal height = math::middleAlignedHeight(layout.total_height / 2.0 + math_axis, qMax(0.0, layout.total_height / 2.0 - math_axis), base_font);

    return QSizeF(layout.total_width, height);
}

void MatrixObject::drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int, const QTextFormat& format)
{
    const QString content = format.property(math::prop::Content).toString();
    const QFont base_font = math::resolveBaseFont(format, document);
    const QString cache_key = QStringLiteral("matrix|") + base_font.key() + QLatin1Char('|') + content;

    math::drawCached(painter, rect, cache_key, [&](QPainter& p, const QRectF& r) {
        const std::shared_ptr<const math::matrix::MatrixLayout> layout_ptr = math::matrix::layoutFor(content, base_font);
        const math::matrix::MatrixLayout& layout = *layout_ptr;

        if (layout.rows.empty()) {
            return;
        }

        const QFontMetricsF fm(base_font);
        const qreal math_axis = fm.xHeight() * 0.5;
        const qreal baseline = math::middleAlignedBaseline(r, base_font);
        const qreal center_y = baseline - math_axis;
        const qreal grid_top = center_y - layout.grid_height / 2.0;

        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(p.pen().color(), 1.2));

        qreal x = r.left();

        if (!layout.left_delim.isEmpty()) {
            math::matrix::drawDelimiter(&p, layout.left_delim, base_font, x, center_y, layout.left_width, layout.delim_height);
            x += layout.left_width + math::matrix::kDelimGap;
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
                line_x += math::matrix::kHPad * (boundary - 1) + math::matrix::kHPad / 2.0;
            }
            p.drawLine(QPointF(line_x, grid_top), QPointF(line_x, grid_top + layout.grid_height));
        }

        const int row_count = static_cast<int>(layout.rows.size());
        for (int line_row : layout.hlines) {
            qreal line_y = grid_top + layout.grid_height;
            if (line_row == 0) {
                line_y = grid_top;
            } else if (line_row > 0 && line_row < row_count) {
                line_y = grid_top;
                for (int row = 0; row < line_row; ++row) {
                    line_y += layout.row_heights.at(row) + math::matrix::kVPad;
                }
                line_y -= math::matrix::kVPad / 2.0;
            }
            p.drawLine(QPointF(grid_left, line_y), QPointF(grid_left + layout.grid_width, line_y));
        }

        qreal row_y = grid_top;
        for (int row_index = 0; row_index < static_cast<int>(layout.rows.size()); ++row_index) {
            const std::vector<math::matrix::MatrixCell>& row = layout.rows[row_index];
            const qreal row_height = layout.row_heights.at(row_index);

            qreal cell_x = x;
            for (int c = 0; c < static_cast<int>(row.size()); ++c) {
                const math::matrix::MatrixCell& cell = row[c];

                if (cell.document) {
                    p.save();
                    p.translate(cell_x + (layout.col_widths.at(c) - cell.size.width()) / 2.0, row_y + (row_height - cell.size.height()) / 2.0);
                    math::minidoc::paint(&p, cell.document.get());
                    p.restore();
                }

                cell_x += layout.col_widths.at(c) + math::matrix::kHPad;
            }

            row_y += row_height + math::matrix::kVPad;
        }

        if (!layout.right_delim.isEmpty()) {
            math::matrix::drawDelimiter(&p, layout.right_delim, base_font, r.right() - layout.right_width, center_y, layout.right_width, layout.delim_height);
        }

        p.restore();
    });
}
