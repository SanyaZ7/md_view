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

enum class Kind : int { Frac, Sqrt, Hat, Operator, Overline, Matrix };

/* Корневой диапазон маркеров: begin — открывающий маркер, end — закрывающий. */
struct Range {
    Kind kind = Kind::Frac;
    int begin = -1;
    int sep = -1;
    int end = -1;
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