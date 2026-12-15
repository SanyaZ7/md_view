#ifndef FONT_UTILS_H
#define FONT_UTILS_H

#include <QFont>
#include <QFontMetricsF>
#include <QtGlobal>

inline QFont make_code_font(int point_size = -1)
{
    QFont font(QStringLiteral("Noto Sans Mono"));
    font.setStyleHint(QFont::Monospace, QFont::PreferMatch);

    if (point_size > 0) {
        font.setPointSize(point_size);
    }

#if QT_VERSION >= QT_VERSION_CHECK(5, 13, 0)
    /*
     * Список семейств: основной шрифт плюс резервные для символов,
     * которых нет в основном (эмодзи, отдельные математические знаки).
     *
     * QFont::setFallbackFamilies() отсутствует в публичном API Qt,
     * поэтому используется QFont::setFamilies(): первое семейство
     * является основным, остальные — резервными.
     */
    font.setFamilies({
        QStringLiteral("Noto Sans Mono"),
        QStringLiteral("Noto Color Emoji"),
        QStringLiteral("Noto Emoji"),
        QStringLiteral("Symbola"),
        QStringLiteral("DejaVu Sans")
    });
#endif

    return font;
}

/*
 * Ширина табуляции в пикселях для QPlainTextEdit::setTabStopDistance.
 *
 * QPlainTextEdit принимает расстояние, а не количество пробелов, поэтому
 * ширина пробела берётся из метрик моноширинного шрифта редактора.
 */
inline qreal tabStopDistance(const QFont &font, int tabStopWidth)
{
    const int spaces = tabStopWidth > 0 ? tabStopWidth : 4;
    const qreal spaceWidth =
        QFontMetricsF(font).horizontalAdvance(QLatin1Char(' '));
    return spaceWidth * spaces;
}

#endif // FONT_UTILS_H
