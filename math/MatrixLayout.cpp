#include "MatrixLayout.h"

#include "MathSupport.h"

#include <QFontMetricsF>
#include <QAbstractTextDocumentLayout>
#include <QHash>
#include <QPainterPath>
#include <QPen>
#include <QStringList>
#include <QTextDocument>

#include <algorithm>

namespace math::matrix {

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
QString envNameFromContent(const QString& raw)
{
    static const QStringList known = {
        QStringLiteral("matrix"), QStringLiteral("pmatrix"),
        QStringLiteral("bmatrix"), QStringLiteral("Bmatrix"),
        QStringLiteral("vmatrix"), QStringLiteral("cases"),
        QStringLiteral("aligned"), QStringLiteral("align"),
        QStringLiteral("array")
    };

    QString best;

    auto is_latin_letter = [](const QChar& symbol) { return symbol.isLetter() && symbol.unicode() < 0x80; };

    for (int i = 0; i < raw.size(); ++i) {
        if (!is_latin_letter(raw.at(i))) {continue;}
        int end = i;
        while (end < raw.size() && is_latin_letter(raw.at(end))) {++end;}
        const QString token = raw.mid(i, end - i);
        if (known.contains(token) && token.size() > best.size()) { best = token;}
        i = end - 1;
    }

    return best;
}

/*
 * Разделители по имени окружения: пустая строка — разделителя нет.
 */
void delimitersForEnv(const QString& env, QString* left, QString* right)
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
MatrixLayout buildLayout(const QString& content, const QFont& base_font)
{
    MatrixLayout layout;

    const int name_end = content.indexOf(math::MatrixNameEnd);
    if (name_end < 0) {return layout;}

    /*
     * Перед kMatrixNameEnd могут идти дополнительные поля:
     *
     *   <env> [E065 <spec>] [E067 <left>] [E068 <right>] E064
     *
     * E065 — спецификация колонок array (c|c), E067/E068 — явные
     * разделители от \left...\right (например, \{ у aligned).
     */
    const QString header = content.left(name_end);

    auto field_pos = [&header](const QChar& marker) { return header.indexOf(marker); };

    int env_end = header.size();
    for (const QChar& marker : {math::MatrixSpecBegin, math::MatrixLeftDelim, math::MatrixRightDelim}) {
        const int pos = field_pos(marker);
        if (pos >= 0 && pos < env_end) {env_end = pos;}
    }
    const QString env_part = header.left(env_end);

    auto field_value = [&header](const QChar& marker, const QList<QChar>& markers) {
        const int pos = header.indexOf(marker);
        if (pos < 0) {return QString();}
        int end = header.size();
        for (const QChar& other : markers) {
            const int other_pos = header.indexOf(other, pos + 1);
            if (other_pos >= 0 && other_pos < end) {end = other_pos;}
        }
        return header.mid(pos + 1, end - pos - 1);
    };

    const QList<QChar> markers = {math::MatrixSpecBegin, math::MatrixLeftDelim, math::MatrixRightDelim};
    layout.column_spec = field_value(math::MatrixSpecBegin, markers);
    const QString left_override = field_value(math::MatrixLeftDelim, markers);
    const QString right_override = field_value(math::MatrixRightDelim, markers);

    layout.env = envNameFromContent(env_part);
    delimitersForEnv(layout.env, &layout.left_delim, &layout.right_delim);
    if (!left_override.isEmpty()) { layout.left_delim = left_override;}
    if (!right_override.isEmpty()) { layout.right_delim = right_override;}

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
    const QStringList row_strings = body.split(math::MatrixRowSep);

    for (int row_index = 0; row_index < row_strings.size(); ++row_index) {
        QString row_string = row_strings.at(row_index);

        /* Отметка \hline в начале строки и (для последней) в конце. */
        if (row_string.startsWith(math::MatrixHline)) {
            row_string.remove(0, 1);
            layout.hlines.append(row_index);
        }
        if (!row_string.isEmpty() && row_string.endsWith(math::MatrixHline)) {
            row_string.chop(1);
            layout.hlines.append(row_index + 1);
        }

        std::vector<MatrixCell> row;
        const QStringList cell_strings = row_string.split(math::MatrixCellSep);

        for (const QString& cell_string : cell_strings) {
            MatrixCell cell;

            if (!cell_string.trimmed().isEmpty()) {
                std::unique_ptr<QTextDocument> document = math::minidoc::create(cell_string, base_font);
                cell.document = std::move(document);
                cell.document->setTextWidth(-1.0);
                cell.size = cell.document->documentLayout()->documentSize();
            }

            row.push_back(std::move(cell));
        }

        layout.rows.push_back(std::move(row));
    }

    if (layout.rows.empty()) {
        return layout;
    }

    const int cols = std::max_element(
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
    layout.grid_width += kHPad() * qMax(0, cols - 1);

    for (qreal height : layout.row_heights) {
        layout.grid_height += height;
    }
    layout.grid_height += kVPad() * qMax(0, static_cast<int>(layout.rows.size()) - 1);

    const QFontMetricsF fm(base_font);

    layout.delim_height = layout.grid_height + 2.0 * kDelimPad();

    if (!layout.left_delim.isEmpty()) {
        layout.left_width = fm.horizontalAdvance(layout.left_delim);
    }
    if (!layout.right_delim.isEmpty()) {
        layout.right_width = fm.horizontalAdvance(layout.right_delim);
    }

    layout.total_width = layout.grid_width;
    if (!layout.left_delim.isEmpty()) {
        layout.total_width += layout.left_width + kDelimGap();
    }
    if (!layout.right_delim.isEmpty()) {
        layout.total_width += layout.right_width + kDelimGap();
    }

    layout.total_height = qMax(layout.grid_height, layout.delim_height);

    return layout;
}

/*
 * Рисует глиф-разделитель, растянутый по высоте height и
 * центрированный по centerY. Растягивается только по вертикали,
 * поэтому толщина штриха горизонтальных частей сохраняется.
 */
static void drawScaledGlyph(QPainter* painter, const QString& glyph, const QFont& font, qreal x, qreal center_y, qreal height)
{
    QPainterPath path;
    path.addText(0.0, 0.0, font, glyph);
    const QRectF bbox = path.boundingRect();

    if (bbox.height() <= 0.0) {return;}

    painter->save();
    painter->translate(x, center_y);
    painter->scale(1.0, height / bbox.height());
    painter->drawText(QPointF(0.0, -bbox.center().y()), glyph);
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
static void drawBraceGlyph(QPainter* painter, bool mirrored, const QFont& font, qreal x, qreal center_y, qreal width, qreal height)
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
    path.cubicTo(stem_x, top, stem_x, top + hook * 0.35, stem_x, top + hook);
    path.lineTo(stem_x, center_y - cusp);
    path.cubicTo(stem_x, center_y - cusp * 0.45, tip_x, center_y - cusp * 0.55, tip_x, center_y);
    path.cubicTo(tip_x, center_y + cusp * 0.55, stem_x, center_y + cusp * 0.45, stem_x, center_y + cusp);
    path.lineTo(stem_x, bottom - hook);
    path.cubicTo(stem_x, bottom - hook * 0.35, stem_x, bottom, hook_x, bottom);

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

/*
 * Квадратные скобки "[", "]" и круглые "(", ")" произвольной высоты.
 *
 * Масштабировать глиф по вертикали нельзя: вместе с длиной растёт и
 * толщина горизонтальных полочек (у квадратных) и дуги (у круглых),
 * скобки превращаются в толстые бруски. Вместо этого рисуем путь с
 * постоянной толщиной штриха: вертикальная стойка и короткие полочки
 * у квадратных, дуга Безье у круглых, прямая у "|". Толщина берётся
 * от размера шрифта и не зависит от высоты.
 */
static void drawBracketGlyph(QPainter* painter, const QString& glyph, const QFont& font,
                             qreal x, qreal center_y, qreal width, qreal height)
{
    if (!painter || width <= 0.0 || height <= 0.0) {
        return;
    }

    const qreal top = center_y - height / 2.0;
    const qreal bottom = center_y + height / 2.0;
    const qreal stroke = qMax(1.2, font.pointSizeF() * 0.1);

    QPen pen = painter->pen();
    pen.setWidthF(stroke);
    pen.setCapStyle(Qt::FlatCap);
    pen.setJoinStyle(Qt::MiterJoin);

    painter->save();
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);

    if (glyph == QStringLiteral("|")) {
        const qreal stem_x = x + width / 2.0;
        painter->drawLine(QPointF(stem_x, top), QPointF(stem_x, bottom));
        painter->restore();
        return;
    }

    if (glyph == QStringLiteral("[") || glyph == QStringLiteral("]")) {
        const bool right = (glyph == QStringLiteral("]"));
        const qreal stem_x = right ? x + width - stroke / 2.0 : x + stroke / 2.0;
        const qreal arm = qMin(qMax(0.0, width - stroke), height * 0.4);
        const qreal arm_x = right ? stem_x - arm : stem_x + arm;

        QPainterPath path;
        path.moveTo(arm_x, top + stroke / 2.0);
        path.lineTo(stem_x, top + stroke / 2.0);
        path.lineTo(stem_x, bottom - stroke / 2.0);
        path.lineTo(arm_x, bottom - stroke / 2.0);
        painter->drawPath(path);
        painter->restore();
        return;
    }

    if (glyph == QStringLiteral("(") || glyph == QStringLiteral(")")) {
        const bool right = (glyph == QStringLiteral(")"));
        const qreal bulge = x + (right ? width : 0.0);
        const qreal edge = x + (right ? 0.0 : width);

        QPainterPath path;
        path.moveTo(edge, top);
        path.cubicTo(bulge, top + height * 0.25, bulge, bottom - height * 0.25,
                     edge, bottom);
        painter->drawPath(path);
        painter->restore();
        return;
    }

    painter->restore();
    drawScaledGlyph(painter, glyph, font, x, center_y, height);
}

void drawDelimiter(QPainter* painter, const QString& glyph, const QFont& font, qreal x, qreal center_y, qreal width, qreal height)
{
    if (glyph == QStringLiteral("{") || glyph == QStringLiteral("}")) {
        drawBraceGlyph(painter, glyph == QStringLiteral("}"), font, x, center_y, width, height);
        return;
    }
    if (glyph == QStringLiteral("[") || glyph == QStringLiteral("]") ||
        glyph == QStringLiteral("(") || glyph == QStringLiteral(")") ||
        glyph == QStringLiteral("|")) {
        drawBracketGlyph(painter, glyph, font, x, center_y, width, height);
        return;
    }
    drawScaledGlyph(painter, glyph, font, x, center_y, height);
}

/*
 * Кэш раскладки матрицы: buildLayout() создаёт мини-документ
 * для каждой ячейки и парсит её HTML, поэтому результат должен
 * переиспользоваться между intrinsicSize() и drawObject(), а также
 * между перерисовками прокрутки.
 */
std::shared_ptr<const MatrixLayout> layoutFor(const QString& content, const QFont& base_font)
{
    static QHash<QString, std::shared_ptr<const MatrixLayout>> cache;
    /*
     * Версия параметров входит в ключ: после изменения отступов
     * матрицы (диалог «Отображение формул…») старые записи просто
     * перестают находиться.
     */
    const QString cache_key = QString::number(math::renderParamsVersion()) + QLatin1Char('|') + base_font.key() + QLatin1Char('|') + content;
    const auto it = cache.constFind(cache_key);
    if (it != cache.constEnd()) {return it.value();}
    std::shared_ptr<const MatrixLayout> layout = std::make_shared<MatrixLayout>(buildLayout(content, base_font));
    if (cache.size() >= 1024) {cache.clear();}
    cache.insert(cache_key, layout);
    return layout;
}

} // namespace math::matrix
