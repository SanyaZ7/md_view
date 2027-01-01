#ifndef EDITORWIDGET_H
#define EDITORWIDGET_H

#include <QWidget>
#include <QPlainTextEdit>
#include <QtGlobal>
#include "settings.h"

#include <memory>

class QContextMenuEvent;
class QPaintEvent;
class QResizeEvent;
class QStackedWidget;
class QShowEvent;
class MarkdownGraphicsView;
class CodeHighlighter;

// ============================================================
// CodeEditor
// ============================================================

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit CodeEditor(QWidget *parent = nullptr);
    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int lineNumberAreaWidth() const;
    void updateLineNumberAreaWidth(int blockCount);
    void setLineNumberAreaVisible(bool visible);
    void setFilePath(const QString &filePath);
    void setRenderMode(bool enabled);
    void setDropFilesAsPaths(bool enabled);

    /*
     * Навигация по исходным строкам (нумерация с нуля).
     *
     * Используются реальные QTextBlock и геометрия QPlainTextEdit,
     * поэтому переносы строк (word wrap) и нумерация строк учитываются.
     * Значение vertical scrollbar в raw-режиме не сопоставляется напрямую
     * с rendered-режимом.
     */
    int firstVisibleSourceLine() const;
    void scrollToSourceLine(int line);

signals:
    void renderModeRequested(bool enabled);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void updateLineNumberAreaRect(const QRect &rect, int dy);
    void updateLineNumberArea();
    void highlightCurrentLine();

private:
    class LineNumberArea *m_lineNumberArea = nullptr;
    void showEvent(QShowEvent *event) override;
    QString m_filePath;
    bool m_renderMd = false;

    /*
     * Владелец — документ редактора (QSyntaxHighlighter удаляется
     * вместе с QTextDocument).
     */
    CodeHighlighter *m_highlighter = nullptr;

    /* Подсветка включается только для исходников C/C++. */
    void updateHighlighterForFile();
    bool m_refreshingHighlighter = false;

    /* Если true — файлы при drop вставляются как текст путей. */
    bool m_dropFilesAsPaths = false;
};

// ============================================================
// LineNumberArea
// ============================================================

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor)
        : QWidget(editor)
        , m_editor(editor)
    {
    }

    QSize sizeHint() const override
    {
        return QSize(m_editor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    CodeEditor *m_editor = nullptr;
};

// ============================================================
// EditorWidget
// ============================================================

class EditorWidget : public QWidget
{
    Q_OBJECT

public:
    explicit EditorWidget(QWidget *parent = nullptr);

    CodeEditor *editor() const
    {
        return m_editor;
    }

    MarkdownGraphicsView *markdownView() const
    {
        return m_markdownView;
    }

    void setFilePath(const QString &filePath);
    QString filePath() const;

    void setPlainText(const QString &text);

    void applySettings(const Settings &settings);

    /*
     * Принудительная перерисовка предпросмотра: пересобирает HTML и
     * заново устанавливает документ, даже если вкладка открыта в
     * исходном режиме. Нужна при смене параметров рендера формул.
     */
    void reparseMarkdown();

    bool renderMode() const
    {
        return m_renderMd;
    }

public slots:
    void setRenderMode(bool enabled);

signals:
    void textChangedFlag();

private slots:
    void updateMarkdownView();
    void syncScrollFromEditor();
    void syncScrollFromMarkdownView();

private:
    CodeEditor *m_editor = nullptr;
    MarkdownGraphicsView *m_markdownView = nullptr;
    QStackedWidget *m_stack = nullptr;
	quint64 m_scrollRequestId = 0;
    QString m_filePath;
    bool m_renderMd = false;
    bool m_blockSignals = false;

    /*
     * Защита от циклической синхронизации прокрутки: программная
     * прокрутка одной стороны не должна запускать синхронизацию
     * обратно к другой стороне.
     */
    bool m_syncingScroll = false;

    /*
     * Установлен на всё время переключения режимов: подавляет
     * live-синхронизацию, пока виджет и его layout перестраиваются
     * (пересчёт sceneRect сам сдвигает scrollbar и не должен
     * запускать обратную прокрутку другой стороны).
     */
    bool m_switchingScroll = false;
};

#endif // EDITORWIDGET_H

