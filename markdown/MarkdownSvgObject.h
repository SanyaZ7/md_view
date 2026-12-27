#ifndef MARKDOWN_SVG_OBJECT_H
#define MARKDOWN_SVG_OBJECT_H

#include <QObject>
#include <QSizeF>
#include <QString>
#include <QTextObjectInterface>

class QPainter;
class QTextDocument;
class QTextFormat;

namespace MarkdownSvgObjects
{
    /*
     * Регистрирует inline-объект для SVG в layout документа.
     */
    void registerHandler(QTextDocument* document);

    /*
     * Превращает маркерные последовательности U+E030 <svg-source> U+E031
     * в inline-объекты (ObjectReplacementCharacter). base_dir
     * используется для разрешения относительных путей SVG-файлов.
     *
     * Если содержимое маркера начинается с '<', оно трактуется как
     * inline SVG и рендерится напрямую; иначе — как путь к файлу.
     */
    void installObjects(QTextDocument* document,
                        const QString& base_dir);
}

class SvgObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static SvgObject* instance();

    QSizeF intrinsicSize(
        QTextDocument* document,
        int posInDocument,
        const QTextFormat& format) override;

    void drawObject(
        QPainter* painter,
        const QRectF& rect,
        QTextDocument* document,
        int posInDocument,
        const QTextFormat& format) override;

private:
    SvgObject();

    // Ограничивает ширину изображения шириной текста документа.
    static const int kRightPad = 0;
};

#endif // MARKDOWN_SVG_OBJECT_H
