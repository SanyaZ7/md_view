#ifndef MARKDOWN_GRAPHICS_VIEW_H
#define MARKDOWN_GRAPHICS_VIEW_H

#include "MarkdownHtmlRenderer.h"
#include "MarkdownNode.h"

#include <QFont>
#include <QGraphicsView>
#include <QString>

#include <string>
#include <utility>
#include <vector>

class QContextMenuEvent;
class QGraphicsProxyWidget;
class QGraphicsTextItem;
class QMouseEvent;
class QPushButton;
class QResizeEvent;
class CodeBlockEditor;

class MarkdownGraphicsView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit MarkdownGraphicsView(QWidget* parent = nullptr);

    void scrollToSourceLine(int line);
    int sourceLineForCurrentScroll() const;

    void setDocument(
        const std::vector<MarkdownNode>& document);

    // Делает активным (перехватывающим колесо мыши) только один блок кода.
    void activateCodeBlock(CodeBlockEditor* active);

    void setRenderMode(bool enabled);
    bool renderMode() const;

    void setCodeBlockMaxLines(int lines);
    int codeBlockMaxLines() const;

    // Ширина табуляции в пробелах для блоков кода в превью.
    void setTabStopWidth(int width);
    int tabStopWidth() const;

    /*
     * Базовая директория md-файла для разрешения относительных
     * путей SVG-изображений.
     */
    void setBaseDir(const QString& dir);
    QString baseDir() const;

signals:
    void renderModeRequested(bool enabled);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QFont text_font_;
    QFont code_font_;
    qreal code_line_height_ = 0.0;
    bool render_mode_ = false;

    std::vector<MarkdownNode> document_;

    void clear_document();
    void render_document();

    struct SourceAnchor {
        /* См. комментарий к CopyButton: конструктор нужен для
         * push_back({...}) при сборке под Qt5 (C++11). */
        SourceAnchor(int l, qreal anchor_y)
            : line(l), y(anchor_y) {}

        int line = -1;
        qreal y = 0.0;
    };

    QGraphicsTextItem* text_item_ = nullptr;
    mutable std::vector<SourceAnchor> source_anchors_;

    /*
     * Исходные строки верхнеуровневых узлов с заданным
     * source_start_line, в порядке появления в документе.
     * По ним строится соответствие raw<->rendered через
     * невидимые маркеры в QTextDocument.
     */
    std::vector<int> nav_source_lines_;

    void rebuildSourceAnchors() const;

    void createCopyButtons(
        const std::vector<MarkdownUtils::CodeBlockInfo>& codes);

    void createScrollableCodeBlocks(
        const std::vector<MarkdownUtils::CodeBlockInfo>& codes);

    void applyCodeBlockHeights(
        const std::vector<MarkdownUtils::CodeBlockInfo>& codes);

    int code_block_max_lines_ = 0; // 0 = без ограничения

    /* Ширина табуляции в пробелах для блоков кода (по умолчанию 4). */
    int tab_stop_width_ = 4;

    /* Применяет tab_stop_width_ ко всем текущим блокам кода. */
    void applyTabStopDistanceToCodeBlocks();

    struct CopyButton {
        /*
         * Явный конструктор: в C++11 (сборка под Qt5) структура
         * с default member initializers не является агрегатной,
         * поэтому push_back({...}) компилируется только при наличии
         * конструктора. В C++14+ (Qt6) он не мешает агрегатной
         * инициализации в остальных местах.
         */
        CopyButton(QPushButton* b, QGraphicsProxyWidget* p, QString c)
            : button(b), proxy(p), code(std::move(c)) {}

        QPushButton* button = nullptr;
        QGraphicsProxyWidget* proxy = nullptr;
        QString code;
    };

    std::vector<CopyButton> copy_buttons_;

    std::vector<CodeBlockEditor*> code_blocks_;
    CodeBlockEditor* active_code_block_ = nullptr;

    /*
     * Базовая директория md-файла для разрешения относительных
     * путей SVG-изображений.
     */
    QString base_dir_;
};

#endif // MARKDOWN_GRAPHICS_VIEW_H

