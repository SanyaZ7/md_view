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
    bool current_display = false;
    int frac_depth = 0;

    for (int i = 0; i < plain.size(); ++i) {
        const QChar symbol = plain.at(i);

        const bool is_open = symbol == FracBegin || symbol == DisplayFracBegin || symbol == SqrtBegin ||
            symbol == HatBegin || symbol == OpBegin || symbol == OverlineBegin || symbol == MatrixBegin ||
            symbol == BigOpBegin || symbol == DelimiterBegin || symbol == ScriptBegin ||
            symbol == ScriptPairBegin;

        const bool is_close = symbol == FracEnd || symbol == DisplayFracEnd || symbol == SqrtEnd ||
            symbol == HatEnd || symbol == OpEnd || symbol == OverlineEnd || symbol == MatrixEnd ||
            symbol == BigOpEnd || symbol == DelimiterEnd || symbol == ScriptEnd ||
            symbol == ScriptPairEnd;

        if (is_open) {
            if (depth == 0) {
                current_begin = i;
                current_sep = -1;
                current_display = symbol == DisplayFracBegin;
                current_kind = (symbol == FracBegin || symbol == DisplayFracBegin) ? Kind::Frac
                               : symbol == SqrtBegin   ? Kind::Sqrt
                               : symbol == HatBegin    ? Kind::Hat
                               : symbol == OverlineBegin ? Kind::Overline
                               : symbol == MatrixBegin ? Kind::Matrix
                               : symbol == BigOpBegin  ? Kind::BigOp
                               : symbol == DelimiterBegin ? Kind::Delimiter
                               : (symbol == ScriptBegin || symbol == ScriptPairBegin) ? Kind::Script
                                                          : Kind::Operator;
                frac_depth = 0;
            }

            if (symbol == FracBegin || symbol == DisplayFracBegin) {
                ++frac_depth;
            }

            ++depth;
            continue;
        }

        if (is_close) {
            --depth;

            if (symbol == FracEnd || symbol == DisplayFracEnd) {
                --frac_depth;
            }

            if (depth == 0 && current_begin >= 0) {
                Range range;
                range.kind = current_kind;
                range.begin = current_begin;
                range.sep = current_sep;
                range.end = i;
                range.display = current_display;
                roots.append(range);

                current_begin = -1;
                current_sep = -1;
                current_display = false;
            }

            continue;
        }

        if ((symbol == FracSep || symbol == DisplayFracSep) && depth == 1 && frac_depth == 1 && current_sep < 0) {
            current_sep = i;
        }

        if (symbol == ScriptPairSep && depth == 1 && current_kind == Kind::Script && current_sep < 0) {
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
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::BigOp), BigOperatorObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Delimiter), DelimiterObject::instance());
        document->documentLayout()->registerHandler(math::objectTypeId(math::Kind::Script), ScriptObject::instance());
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
                 * AlignMiddle нужен всем дробям: черта всегда лежит на
                 * math axis, а знаменатель (в том числе вложенный)
                 * свисает под базовую линию, поэтому его выступ должен
                 * входить в строку и перерисовываться при прокрутке.
                 */
                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);

                object_format.setObjectType(math::objectTypeId(math::Kind::Frac));
                object_format.setProperty(math::prop::FracNum, num);
                object_format.setProperty(math::prop::FracDen, den);
                object_format.setProperty(math::prop::Display, range.display);
                break;
            }
            case math::Kind::Sqrt: {
                /*
                 * \sqrt[n]{...}: индекс корня передаётся маркерами
                 * U+E096 <степень> U+E097 сразу после SqrtBegin.
                 * Без индекса корень начинается сразу после SqrtBegin.
                 */
                int radicand_begin = range.begin + 1;
                const int index_end_pos = plain.indexOf(math::SqrtIndexBegin, radicand_begin);

                if (index_end_pos == radicand_begin) {
                    const int index_close = plain.indexOf(math::SqrtIndexEnd, radicand_begin + 1);

                    if (index_close < 0 || index_close >= range.end) {
                        continue;
                    }

                    const QString index =
                        math::extractHtmlFragment(document, radicand_begin + 1, index_close - 1);

                    object_format.setProperty(math::prop::SqrtIndex, index);
                    radicand_begin = index_close + 1;
                }

                const QString radicand = math::extractHtmlFragment(document, radicand_begin, range.end - 1);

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
            case math::Kind::BigOp: {
                /*
                 * Содержимое: <символ> U+E071 <режим> U+E072 <низ>
                 * U+E073 <верх> U+E074. Позиции подмаркеров ищем в
                 * plain-тексте: они уникальны внутри диапазона.
                 */
                const int mode_pos = plain.indexOf(math::BigOpMode, range.begin + 1);
                const int low_pos = plain.indexOf(math::BigOpLow, mode_pos + 1);
                const int high_pos = plain.indexOf(math::BigOpHigh, low_pos + 1);

                if (mode_pos < 0 || low_pos < 0 || high_pos < 0) {
                    continue;
                }

                const QString symbol = plain.mid(range.begin + 1, mode_pos - range.begin - 1);
                const QString mode = mode_pos + 1 < plain.size() ? plain.mid(mode_pos + 1, 1) : QStringLiteral("a");
                const QString low = math::extractHtmlFragment(document, low_pos + 1, high_pos - 1);
                const QString high = math::extractHtmlFragment(document, high_pos + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::BigOp));
                object_format.setProperty(math::prop::Content, symbol);
                object_format.setProperty(math::prop::BigOpMode, mode);
                object_format.setProperty(math::prop::BigOpLow, low);
                object_format.setProperty(math::prop::BigOpHigh, high);
                break;
            }
            case math::Kind::Delimiter: {
                /*
                 * Содержимое: U+E076 <левая> U+E077 <правая>
                 * U+E078 <HTML содержимого> U+E079.
                 */
                const int left_pos = plain.indexOf(math::DelimiterLeft, range.begin + 1);
                const int right_pos = plain.indexOf(math::DelimiterRight, left_pos + 1);
                const int content_pos = plain.indexOf(math::DelimiterContent, right_pos + 1);

                if (left_pos < 0 || right_pos < 0 || content_pos < 0) {
                    continue;
                }

                const QString left = plain.mid(left_pos + 1, right_pos - left_pos - 1);
                const QString right = plain.mid(right_pos + 1, content_pos - right_pos - 1);
                const QString content = math::extractHtmlFragment(document, content_pos + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::Delimiter));
                object_format.setProperty(math::prop::Content, content);
                object_format.setProperty(math::prop::DelimLeft, left);
                object_format.setProperty(math::prop::DelimRight, right);
                break;
            }
            case math::Kind::Script: {
                /*
                 * Одиночный скрипт: U+E090 <режим> U+E091 <HTML> U+E092.
                 * Пара столбиком: U+E093 <низ> U+E094 <верх> U+E095.
                 * В последнем случае режим — 'b', а содержимое
                 * раскладывается по полям BigOpLow/BigOpHigh.
                 */
                if (range.sep >= 0) {
                    const QString low = math::extractHtmlFragment(document, range.begin + 1, range.sep - 1);
                    const QString high = math::extractHtmlFragment(document, range.sep + 1, range.end - 1);

                    object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                    object_format.setObjectType(math::objectTypeId(math::Kind::Script));
                    object_format.setProperty(math::prop::ScriptMode, QStringLiteral("b"));
                    object_format.setProperty(math::prop::BigOpLow, low);
                    object_format.setProperty(math::prop::BigOpHigh, high);
                    break;
                }

                const int mode_pos = range.begin + 1;
                const int content_pos = plain.indexOf(math::ScriptMode, mode_pos + 1);

                if (content_pos < 0) {
                    continue;
                }

                const QString mode = plain.mid(mode_pos, content_pos - mode_pos);
                const QString content = math::extractHtmlFragment(document, content_pos + 1, range.end - 1);

                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
                object_format.setObjectType(math::objectTypeId(math::Kind::Script));
                object_format.setProperty(math::prop::Content, content);
                object_format.setProperty(math::prop::ScriptMode, mode);
                break;
            }
            case math::Kind::Operator: {
                const QString symbol = plain.mid(range.begin + 1, range.end - range.begin - 1);

                /*
                 * AlignMiddle, как у остальных объектов: базовая линия
                 * восстанавливается из rect через middleAlignedBaseline(),
                 * поэтому смещение оператора по вертикали (в том числе
                 * вниз, под базовую линию) целиком входит в rect.
                 */
                object_format.setVerticalAlignment(QTextCharFormat::AlignMiddle);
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
