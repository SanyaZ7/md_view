#ifndef SETTINGS_H
#define SETTINGS_H

#include <QString>
#include "MathSupport.h"

struct Settings
{
    bool lineNumbers = false;
    bool wordWrap    = false;

    bool limitCodeBlockHeight = false;
    int  codeBlockMaxLines    = 20;

    bool dropFilesAsPaths   = false;

    // Ширина табуляции в пробелах (применяется и в редакторе, и в блоках кода).
    int  tabStopWidth         = 4;

    // Параметры отрисовки LaTeX-формуел (диалог «Отображение формул…»).
    math::RenderParams mathRender;
};

// Путь к файлу настроек (в папке проекта)
QString settingsFilePath();

// Загрузка / сохранение
Settings loadSettings();
void     saveSettings(const Settings &s);

#endif // SETTINGS_H
