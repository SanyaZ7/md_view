#include "MarkdownSvgObject.h"

#include <QAbstractTextDocumentLayout>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QTextCursor>
#include <QTextDocument>

/*
 * Маркеры SVG-изображений из Private Use Area:
 *   U+E030 <url или inline-svg> U+E031
 *
 * Если содержимое начинается с '<', оно трактуется как inline SVG.
 * Иначе — как путь к файлу (абсолютный или относительный base_dir).
 */
static const QChar kSvgBegin(QChar(0xE030));
static const QChar kSvgEnd(QChar(0xE031));

static const int kSvgObjectType = QTextFormat::UserObject + 4;
static const int kSvgUrlProperty = QTextFormat::UserProperty + 4;
static const int kMaxSvgCacheSize = 50;

static QHash<QString, QPixmap>& svgPixmapCache()
{
    static QHash<QString, QPixmap> cache;
    return cache;
}

static bool isInlineSvg(const QString& source)
{
    const QString trimmed = source.trimmed();
    return trimmed.startsWith(QLatin1Char('<'));
}

static QString svgCacheKey(const QString& source)
{
    if (!isInlineSvg(source)) {
        return source;
    }

    const QByteArray hash =
        QCryptographicHash::hash(
            source.toUtf8(),
            QCryptographicHash::Sha1).toHex();
    return QStringLiteral("inline:") + QString::fromLatin1(hash);
}

static QPixmap loadSvgPixmap(const QString& source,
                             qreal& width,
                             qreal& height)
{
    const QString key = svgCacheKey(source);
    QHash<QString, QPixmap>& cache = svgPixmapCache();
    if (cache.contains(key)) {
        const QPixmap pm = cache.value(key);
        width = pm.width();
        height = pm.height();
        return pm;
    }

    QPixmap pm;
    if (isInlineSvg(source)) {
        pm.loadFromData(source.toUtf8(), "svg");
    } else {
        pm.load(source);
    }

    if (!pm.isNull()) {
        width = pm.width();
        height = pm.height();

        while (cache.size() >= kMaxSvgCacheSize) {
            cache.erase(cache.begin());
        }
        cache.insert(key, pm);
    } else {
        width = 0;
        height = 0;
    }

    return pm;
}

SvgObject::SvgObject() = default;

SvgObject* SvgObject::instance()
{
    static SvgObject object;
    return &object;
}

QSizeF SvgObject::intrinsicSize(
    QTextDocument* document,
    int,
    const QTextFormat& format)
{
    const QString source =
        format.property(kSvgUrlProperty).toString();

    qreal w = 0.0;
    qreal h = 0.0;
    const QPixmap pm = loadSvgPixmap(source, w, h);

    if (pm.isNull()) {
        const int pixel_size =
            format.toCharFormat().font().pixelSize();
        const qreal fallback =
            pixel_size > 0 ? static_cast<qreal>(pixel_size) : 14.0;
        return QSizeF(fallback * 2.0, fallback);
    }

    const qreal doc_width =
        document ? document->textWidth() : -1.0;

    if (doc_width > 0.0 && w > doc_width) {
        const qreal scale = doc_width / w;
        w = doc_width;
        h *= scale;
    }

    return QSizeF(w, h);
}

void SvgObject::drawObject(
    QPainter* painter,
    const QRectF& rect,
    QTextDocument*,
    int,
    const QTextFormat& format)
{
    const QString source =
        format.property(kSvgUrlProperty).toString();

    qreal w = 0.0;
    qreal h = 0.0;
    const QPixmap pm = loadSvgPixmap(source, w, h);

    if (pm.isNull() || rect.width() <= 0.0 || rect.height() <= 0.0) {
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawPixmap(rect.toRect(), pm);
    painter->restore();
}

namespace MarkdownSvgObjects
{
    void registerHandler(QTextDocument* document)
    {
        if (!document || !document->documentLayout()) {
            return;
        }

        document->documentLayout()->registerHandler(
            kSvgObjectType,
            SvgObject::instance());
    }

    void installObjects(QTextDocument* document,
                        const QString& base_dir)
    {
        if (!document) {
            return;
        }

        const QString plain = document->toPlainText();
        if (plain.isEmpty()) {
            return;
        }

        QList<QPair<int, int>> ranges;
        int begin_pos = -1;

        for (int i = 0; i < plain.size(); ++i) {
            const QChar symbol = plain.at(i);
            if (symbol == kSvgBegin) {
                begin_pos = i;
            } else if (symbol == kSvgEnd && begin_pos >= 0) {
                ranges.append(qMakePair(begin_pos, i));
                begin_pos = -1;
            }
        }

        if (ranges.isEmpty()) {
            return;
        }

        QTextCursor cursor(document);

        for (int r = ranges.size() - 1; r >= 0; --r) {
            const int begin = ranges.at(r).first;
            const int end = ranges.at(r).second;

            QString source = plain.mid(begin + 1, end - begin - 1);

            if (!isInlineSvg(source)) {
                if (!QFileInfo(source).isAbsolute() && !base_dir.isEmpty()) {
                    source = QDir(base_dir).absoluteFilePath(source);
                }
            }

            QFont base_font;
            {
                QTextCursor probe(document);
                probe.setPosition(begin);
                base_font = probe.charFormat().font();
            }

            if (base_font.pointSizeF() <= 0.0 &&
                base_font.pixelSize() <= 0) {
                base_font = document->defaultFont();
            }

            QTextCharFormat object_format;
            object_format.setFont(base_font);
            object_format.setObjectType(kSvgObjectType);
            object_format.setProperty(kSvgUrlProperty, source);

            cursor.setPosition(begin);
            cursor.setPosition(end + 1, QTextCursor::KeepAnchor);
            cursor.insertText(
                QString(QChar(QChar::ObjectReplacementCharacter)),
                object_format);
        }
    }
}
