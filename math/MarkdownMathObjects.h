#ifndef MARKDOWN_MATH_OBJECTS_H
#define MARKDOWN_MATH_OBJECTS_H

#include <QTextObjectInterface>
#include <QObject>
#include <QFont>
#include <QSizeF>

class QPainter;
class QTextDocument;
class QTextFormat;

namespace MarkdownMathObjects
{
    /*
     * Регистрирует обработчики пользовательских inline-объектов
     * в layout указанного QTextDocument.
     */
    void registerHandlers(QTextDocument* document);

    /*
     * Единый проход по документу: превращает маркерные
     * последовательности PUA в inline-объекты.
     */
    void installObjects(QTextDocument* document);
}

class FractionObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    // Единый экземпляр на всё приложение: его можно регистрировать
    // одновременно в основном и во вложенных мини-документах дробей.
    static FractionObject* instance();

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
    FractionObject();

    static const int kFracHPad = 4;
    static const int kFracBarGap = 2;
};

class SqrtObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static SqrtObject* instance();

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
    SqrtObject();

    static const int kRadicalWidth = 11;
    static const int kVinculumGap = 3;
    static const int kRightPad = 2;
};

class HatObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static HatObject* instance();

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
    HatObject();

    static const int kHatWidth = 9;
    static const int kHatHeight = 5;
    static const int kHatGap = 1;
    static const int kRightPad = 2;
};

/*
 * Inline-объект \overline{...}: рисует черту по всей ширине
 * аргумента, не смещая его базовую линию.
 */
class OverlineObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static OverlineObject* instance();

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
    OverlineObject();

    static const int kOverlineGap = 2;
    static const int kRightPad = 2;
};

/*
 * Inline-объект оператора на математической оси (=, +, −).
 * Рисует символ с точным вертикальным смещением к середине
 * x-height (math axis), поскольку Qt HTML не поддерживает
 * произвольный vertical-align.
 */
class OperatorObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static OperatorObject* instance();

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
    OperatorObject();
};

/*
 * Inline-объект окружений матриц и систем
 * (\begin{pmatrix}...\end{pmatrix}, \begin{cases}...\end{cases},
 * \begin{align}...\end{align} и т.п.): рисует сетку ячеек и
 * разделители — круглые скобки у pmatrix, квадратные у bmatrix,
 * фигурную скобку у cases, без разделителей у matrix/align.
 *
 * Содержимое (имя окружения, ячейки, разделители строк и ячеек)
 * передаётся свойством kMathContentProperty в виде PUA-маркеров,
 * которые генерирует math_renderer.
 */
class MatrixObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static MatrixObject* instance();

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
    MatrixObject();
};

/*
 * Inline-объект крупного оператора display-формулы (\sum, \int,
 * \lim...): рисует увеличенный глиф и пределы — сверху и снизу
 * (\sum, \lim) либо справа верхним/нижним индексом (\int).
 */
class BigOperatorObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static BigOperatorObject* instance();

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
    BigOperatorObject();
};

/*
 * Inline-объект растяжимых скобок \left...\right: рисует содержимое
 * мини-документом, а скобки растягивает по его высоте.
 */
class DelimiterObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static DelimiterObject* instance();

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
    DelimiterObject();
};

/*
 * Inline-объект степени/индекса (x^2, a_i): рисует содержимое
 * скриптовым размером 0.62 с плотной посадкой относительно базовой
 * линии — вместо <sup>/<sub>, которые Qt уменьшает до ~0.58 и
 * далеко отрывает от основания. Пара индекс+степень (a_i^2) рисуется
 * столбиком.
 */
class ScriptObject : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static ScriptObject* instance();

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
    ScriptObject();
};

#endif // MARKDOWN_MATH_OBJECTS_H

