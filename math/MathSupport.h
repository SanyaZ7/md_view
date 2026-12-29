#pragma once

#include <QChar>
#include <QFont>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTextFormat>

#include <functional>
#include <memory>

class QPainter;
class QTextDocument;

namespace math {

/*
 * Скриптовый масштаб (пределы, показатели, индексы). В TeX это ~0.7,
 * но в Qt-отрисовке 0.7 выглядел крупнее эталона — берём 0.56.
 */
inline constexpr qreal kScriptScale = 0.56;

/* --- протокол маркеров (значения фиксированы, менять нельзя) --- */
inline constexpr QChar FracBegin(0xE000);
inline constexpr QChar FracSep(0xE001);
inline constexpr QChar FracEnd(0xE002);

inline constexpr QChar SqrtBegin(0xE010);
inline constexpr QChar SqrtEnd(0xE011);

inline constexpr QChar HatBegin(0xE020);
inline constexpr QChar HatEnd(0xE021);

inline constexpr QChar OpBegin(0xE040);
inline constexpr QChar OpEnd(0xE041);

inline constexpr QChar OverlineBegin(0xE050);
inline constexpr QChar OverlineEnd(0xE051);

/*
 * Маркеры окружений матриц и систем:
 *   U+E060 <имя окружения> U+E064 <ячейка> [U+E063 <ячейка>]*
 *           [U+E062 <строка>]* U+E061
 */
inline constexpr QChar MatrixBegin(0xE060);
inline constexpr QChar MatrixEnd(0xE061);
inline constexpr QChar MatrixRowSep(0xE062);
inline constexpr QChar MatrixCellSep(0xE063);
inline constexpr QChar MatrixNameEnd(0xE064);
/* U+E065 открывает спецификацию колонок array (c|c), U+E066 — \hline. */
inline constexpr QChar MatrixSpecBegin(0xE065);
inline constexpr QChar MatrixHline(0xE066);
/*
 * U+E067 / U+E068 передают явные разделители, приклеенные к матрице
 * (\left\{ \begin{aligned} ... \right.), когда у окружения своих
 * разделителей нет.
 */
inline constexpr QChar MatrixLeftDelim(0xE067);
inline constexpr QChar MatrixRightDelim(0xE068);

/*
 * Крупные операторы (display-режим):
 *   U+E070 <символ> U+E071 <режим> U+E072 <нижний предел>
 *   U+E073 <верхний предел> U+E074
 */
inline constexpr QChar BigOpBegin(0xE070);
inline constexpr QChar BigOpMode(0xE071);
inline constexpr QChar BigOpLow(0xE072);
inline constexpr QChar BigOpHigh(0xE073);
inline constexpr QChar BigOpEnd(0xE074);

/*
 * Растяжимые скобки \left...\right:
 *   U+E075 U+E076 <левая> U+E077 <правая> U+E078 <содержимое> U+E079
 */
inline constexpr QChar DelimiterBegin(0xE075);
inline constexpr QChar DelimiterLeft(0xE076);
inline constexpr QChar DelimiterRight(0xE077);
inline constexpr QChar DelimiterContent(0xE078);
inline constexpr QChar DelimiterEnd(0xE079);

/*
 * Дробь в display-режиме (полноразмерная):
 *   U+E080 <числитель> U+E081 <знаменатель> U+E082
 */
inline constexpr QChar DisplayFracBegin(0xE080);
inline constexpr QChar DisplayFracSep(0xE081);
inline constexpr QChar DisplayFracEnd(0xE082);

/*
 * Степень/индекс:
 *   U+E090 <режим 'u'|'d'> U+E091 <HTML> U+E092
 */
inline constexpr QChar ScriptBegin(0xE090);
inline constexpr QChar ScriptMode(0xE091);
inline constexpr QChar ScriptEnd(0xE092);

/*
 * Пара скриптов (нижний + верхний столбиком):
 *   U+E093 <нижний HTML> U+E094 <верхний HTML> U+E095
 */
inline constexpr QChar ScriptPairBegin(0xE093);
inline constexpr QChar ScriptPairSep(0xE094);
inline constexpr QChar ScriptPairEnd(0xE095);

enum class Kind : int { Frac, Sqrt, Hat, Operator, Overline, Matrix, BigOp, Delimiter, Script };

/* Корневой диапазон маркеров: begin — открывающий маркер, end — закрывающий. */
struct Range {
    Kind kind = Kind::Frac;
    int begin = -1;
    int sep = -1;
    int end = -1;
    /* true для полноразмерной display-дроби (U+E080..U+E082). */
    bool display = false;
};

/* Сканер маркеров одним проходом; реализация в MarkdownMathObjects.cpp. */
QList<Range> scanRanges(const QString& plain);

/* Тип пользовательского объекта для QTextObjectInterface (UserObject + N). */
int objectTypeId(Kind kind);

/* Хук регистрации обработчиков для мини-документов; реализация в MarkdownMathObjects.cpp. */
void registerAllHandlers(QTextDocument* document);

namespace prop {
inline constexpr int FracNum = QTextFormat::UserProperty + 1;
inline constexpr int FracDen = QTextFormat::UserProperty + 2;
inline constexpr int Content = QTextFormat::UserProperty + 3;
/* true для полноразмерной display-дроби. */
inline constexpr int Display = QTextFormat::UserProperty + 4;
/* Крупный оператор: режим ('a'/'b'/'s') и пределы. */
inline constexpr int BigOpMode = QTextFormat::UserProperty + 5;
inline constexpr int BigOpLow = QTextFormat::UserProperty + 6;
inline constexpr int BigOpHigh = QTextFormat::UserProperty + 7;
/* Растяжимые скобки: левый и правый глифы. */
inline constexpr int DelimLeft = QTextFormat::UserProperty + 8;
inline constexpr int DelimRight = QTextFormat::UserProperty + 9;
/* Степень/индекс: режим ('u'/'d'). */
inline constexpr int ScriptMode = QTextFormat::UserProperty + 10;
} // namespace prop

/* --- кэши --- */
void drawCached(QPainter* painter, const QRectF& rect, const QString& key,
                const std::function<void(QPainter&, const QRectF&)>& render);
QSizeF cachedSize(const QString& key, const std::function<QSizeF()>& measure);

/* --- текст и метрики --- */
QString extractHtmlFragment(QTextDocument* document, int begin, int endInclusive);
bool containsNestedMath(const QString& part);
QFont resolveBaseFont(const QTextFormat& format, QTextDocument* document);
bool isMiddleAligned(const QTextFormat& format);
qreal middleAlignedHeight(qreal max_up, qreal max_down, const QFont& font);
qreal middleAlignedBaseline(const QRectF& rect, const QFont& font);

struct PartMetrics {
    QSizeF size;
    qreal ascent = 0.0;
};

PartMetrics measurePart(const QString& html, const QFont& font);

namespace minidoc {
/* Дробь рисуется чуть меньше основного текста, как в TeX (factor 0.9). */
QFont scaledFont(const QFont& base_font, qreal factor);
std::unique_ptr<QTextDocument> create(const QString& html, const QFont& part_font);
void paint(QPainter* painter, QTextDocument* document);
} // namespace minidoc

} // namespace math