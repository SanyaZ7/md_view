#include "MarkdownMathObjects.h"

#include "MathSupport.h"

#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFormat>

namespace math {

/*
 * Сканер маркеров PUA одним проходом со стеком открытых
 * последовательностей. Возвращает только корневые (depth 0)
 * диапазоны. Правила: kFracSep учитывается только на глубине 1 при
 * frac_depth == 1; для Kind::Operator содержимое берётся из plain
 * text, для остальных — через extractHtmlFragment.
 */
QList<Range> scanRanges(const QString& plain)
{
    QList<Range> roots;

    int depth = 0;
    int current_begin = -1;
    int current_sep = -1;
    Kind current_kind = Kind::Frac;
    int frac_depth = 0;

    for (int i = 0; i < plain.size(); ++i) {
        const QChar symbol = plain.at(i);

        const bool is_open = symbol == FracBegin || symbol == SqrtBegin || symbol == HatBegin || symbol == OpBegin ||
            symbol == OverlineBegin || symbol == MatrixBegin;

        const bool is_close = symbol == FracEnd || symbol == SqrtEnd || symbol == HatEnd || symbol == OpEnd ||
            symbol == OverlineEnd || symbol == MatrixEnd;

        if (is_open) {
            if (depth == 0) {
                current_begin = i;
                current_sep = -1;
                current_kind = symbol == FracBegin    ? Kind::Frac
                               : symbol == SqrtBegin   ? Kind::Sqrt
                               : symbol == HatBegin    ? Kind::Hat
                               : symbol == OverlineBegin ? Kind::Overline
                               : symbol == MatrixBegin ? Kind::Matrix
                                                       : Kind::Operator;
                frac_depth = 0;
            }

            if (symbol == FracBegin) {
                ++frac_depth;
            }

            ++depth;
            continue;
        }

        if (is_close) {
            --depth;

            if (symbol == FracEnd) {
                --frac_depth;
            }

            if (depth == 0 && current_begin >= 0) {
                Range range;
                range.kind = current_kind;
                range.begin = current_begin;
                range.sep = current_sep;
                range.end = i;
                roots.append(range);

                current_begin = -1;
                current_sep = -1;
            }

            continue;
        }

        if (symbol == FracSep && depth == 1 && frac_depth == 1 && current_sep < 0) {
            current_sep = i;
        }
    }

    return roots;
}

void registerAllHandlers(QTextDocument* document)
{
    MarkdownMathObjects::registerHandlers(document);
}

} // namespace math

namespace {

/*
 * Базовый шрифт в позиции документа с запасным вариантом
 * document->defaultFont().
 */
QFont fontAtPosition(QTextDocument* document, int position)
{
    QTextCursor probe(document);
    probe.setPosition(position);

    QFont base_font = probe.charFormat().font();

    if (base_font.pointSizeF() <= 0.0 && base_font.pixelSize() <= 0) {
        base_font = document->defaultFont();
    }

    return base_font;
}

} // namespace

namespace MarkdownMathObjects
{
    void registerHandlers(QTextDocument* document)
    {
        if (!document || !document->documentLayout()) {
            return;
        }

        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Frac), FractionObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Sqrt), SqrtObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Hat), HatObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Operator), OperatorObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Overline), OverlineObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Matrix), MatrixObject::instance());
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

        const QList<math::Range> roots = math::scanRanges(plain);

        if (roots.isEmpty()) {
            return;
        }

        QTextCursor cursor(document);

        // Замена справа налево, чтобы позиции предыдущих
        // корневых диапазонов не сбивались.
        for (int r = roots.size() - 1; r >= 0; --r) {
            const math::Range& range = roots.at(r);

            QTextCharFormat object_format;
            object_format.setFont(fontAtPosition(document, range.begin));

            switch (range.kind) {
            case math::Kind::Frac: {
                if (range.sep <= range.begin) {
                    continue;
                }

                const QString num = math::extractHtmlFragment(document, range.begin + 1, range.sep - 1);
                const QString den = math::extractHtmlFragment(document, range.sep + 1, range.end - 1);

                /*
                 * Вложенная дробь целиком помещается над базовой
                 * линией (descent == 0), поэтому AlignMiddle ей не
                 * нужен: он добавил бы лишний descent. Простым
                 * дробям он нужен, чтобы свисающий знаменатель
                 * входил в строку и перерисовывался при прокрутке.
                 */
                if (!math::containsNestedMath(num) && !math::containsNestedMath(den)) {
                    object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                }

                object_format.setObjectType(math::objectTypeId(math::Kind::Frac));
                object_format.setProperty(math::prop::FracNum, num);
                object_format.setProperty(math::prop::FracDen, den);
                break;
            }
            case math::Kind::Sqrt: {
                const QString radicand = math::extractHtmlFragment(document, range.begin + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::Sqrt));
                object_format.setProperty(math::prop::Content, radicand);
                break;
            }
            case math::Kind::Hat: {
                const QString argument = math::extractHtmlFragment(document, range.begin + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::Hat));
                object_format.setProperty(math::prop::Content, argument);
                break;
            }
            case math::Kind::Overline: {
                const QString argument = math::extractHtmlFragment(document, range.begin + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::Overline));
                object_format.setProperty(math::prop::Content, argument);
                break;
            }
            case math::Kind::Matrix: {
                /*
                 * Всё содержимое (имя окружения, ячейки, PUA-разделители
                 * строк и ячеек) передаётся объекту как есть: MatrixObject
                 * разбирает его сам в buildLayout().
                 */
                const QString matrix_content = math::extractHtmlFragment(document, range.begin + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::Matrix));
                object_format.setProperty(math::prop::Content, matrix_content);
                break;
            }
            case math::Kind::Operator: {
                const QString symbol = plain.mid(range.begin + 1, range.end - range.begin - 1);

                /*
                 * Операторы не выше строки, поэтому им нужен обычный
                 * AlignBaseline: rect.bottom() тогда точно равен
                 * baseline, и math axis считается от него.
                 */
                object_format.setVerticalAlignment(QTextCharFormat::AlignBaseline);
                object_format.setObjectType(math::objectTypeId(math::Kind::Operator));
                object_format.setProperty(math::prop::Content, symbol);
                break;
            }
            default:
                continue;
            }

            cursor.setPosition(range.begin);
            cursor.setPosition(range.end + 1, QTextCursor::KeepAnchor);

            cursor.insertText(QString(QChar(QChar::ObjectReplacementCharacter)), object_format);
        }
    }
}
