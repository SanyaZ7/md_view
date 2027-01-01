#pragma once

#include <QFont>
#include <QList>
#include <QPainter>
#include <QSizeF>
#include <QString>

#include <memory>
#include <vector>

class QTextDocument;

#include "MathSupport.h"

namespace math::matrix {

/*
 * Геометрия сетки матриц: отступы между ячейками и зазор, на который
 * разделители (скобки) выступают за сетку. В диалоге «Отображение
 * формул…» эти величины больше не настраиваются; значения — прежние
 * исторические константы (визуально приемлемые).
 * Имена и место объявления сохранены, чтобы не менять вызовы в
 * MatrixLayout.cpp и MatrixObject::drawObject().
 */
inline constexpr qreal kHPad() { return 8.0; }
inline constexpr qreal kVPad() { return 3.0; }
inline constexpr qreal kDelimPad() { return 1.0; }
inline constexpr qreal kDelimGap() { return 4.0; }

/*
 * Одна ячейка матрицы: мини-документ с её содержимым и размер.
 */
struct MatrixCell {
    std::unique_ptr<QTextDocument> document;
    QSizeF size;
};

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

/* Имя окружения матрицы: только латинские буквы. */
QString envNameFromContent(const QString& raw);

/* Разделители по имени окружения: пустая строка — разделителя нет. */
void delimitersForEnv(const QString& env, QString* left, QString* right);

/* Разбирает содержимое объекта и строит мини-документы ячеек. */
MatrixLayout buildLayout(const QString& content, const QFont& base_font);

/* Кэшированная раскладка (кэш на 1024 записи с clear при переполнении). */
std::shared_ptr<const MatrixLayout> layoutFor(const QString& content, const QFont& base_font);

/* Рисует глиф-разделитель, растянутый по высоте height и центрированный по centerY. */
void drawDelimiter(QPainter* painter, const QString& glyph, const QFont& font,
                   qreal x, qreal center_y, qreal width, qreal height);

} // namespace math::matrix