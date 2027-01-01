#include "settings.h"

#include <QSettings>
#include <QCoreApplication>
#include <QDir>

/*
 * Версия набора параметров формул. При изменении состава/смысла
 * ключей [math] её нужно увеличить: старые значения из settings.ini
 * будут проигнорированы и заменены дефолтами из math::RenderParams,
 * а при следующем сохранении файл перепишется в новом формате.
 */
static constexpr int kMathSettingsVersion = 5;

// Файл лежит рядом с исполняемым файлом (папка проекта / build)
QString settingsFilePath()
{
    QString dir = QCoreApplication::applicationDirPath();
    return QDir(dir).filePath("settings.ini");
}

Settings loadSettings()
{
    QSettings ini(settingsFilePath(), QSettings::IniFormat);

    Settings s;
    s.lineNumbers = ini.value("view/lineNumbers", false).toBool();
    s.wordWrap    = ini.value("view/wordWrap",    false).toBool();

    s.limitCodeBlockHeight = ini.value("view/limitCodeBlockHeight", false).toBool();
    s.codeBlockMaxLines    = qMax(8, ini.value("view/codeBlockMaxLines", 20).toInt());

    s.dropFilesAsPaths   = ini.value("view/dropFilesAsPaths", false).toBool();
    s.tabStopWidth       = qBound(1, ini.value("view/tabStopWidth", 4).toInt(), 16);

    const math::RenderParams defaults;
    const int math_version = ini.value("math/version", 1).toInt();

    /* Старые ключи [math] из файла не читаем: они могут иметь другой смысл. */
    if (math_version >= kMathSettingsVersion) {
        s.mathRender.scriptScale       = ini.value("math/scriptScale", defaults.scriptScale).toDouble();
        s.mathRender.superScale        = ini.value("math/superScale", defaults.superScale).toDouble();
        s.mathRender.subScale          = ini.value("math/subScale", defaults.subScale).toDouble();
        s.mathRender.superRise         = ini.value("math/superRise", defaults.superRise).toDouble();
        s.mathRender.subDrop           = ini.value("math/subDrop", defaults.subDrop).toDouble();
        s.mathRender.pairRowGap        = ini.value("math/pairRowGap", defaults.pairRowGap).toDouble();
        s.mathRender.scriptGapX        = ini.value("math/scriptGapX", defaults.scriptGapX).toDouble();
        s.mathRender.hatGap            = ini.value("math/hatGap", defaults.hatGap).toDouble();
        s.mathRender.operatorAxisShift = ini.value("math/operatorAxisShift", defaults.operatorAxisShift).toDouble();
        s.mathRender.operatorGap       = ini.value("math/operatorGap", defaults.operatorGap).toDouble();
        s.mathRender.fracBarGap        = ini.value("math/fracBarGap", defaults.fracBarGap).toDouble();
        s.mathRender.sqrtIndexGap      = ini.value("math/sqrtIndexGap", defaults.sqrtIndexGap).toDouble();
    }
    return s;
}

void saveSettings(const Settings &s)
{
    QSettings ini(settingsFilePath(), QSettings::IniFormat);

    ini.setValue("view/lineNumbers", s.lineNumbers);
    ini.setValue("view/wordWrap",    s.wordWrap);

    ini.setValue("view/limitCodeBlockHeight", s.limitCodeBlockHeight);
    ini.setValue("view/codeBlockMaxLines",    qMax(8, s.codeBlockMaxLines));

    ini.setValue("view/dropFilesAsPaths", s.dropFilesAsPaths);
    ini.setValue("view/tabStopWidth", qBound(1, s.tabStopWidth, 16));

    ini.setValue("math/scriptScale", s.mathRender.scriptScale);
    ini.setValue("math/superScale", s.mathRender.superScale);
    ini.setValue("math/subScale", s.mathRender.subScale);
    ini.setValue("math/superRise", s.mathRender.superRise);
    ini.setValue("math/subDrop", s.mathRender.subDrop);
    ini.setValue("math/pairRowGap", s.mathRender.pairRowGap);
    ini.setValue("math/scriptGapX", s.mathRender.scriptGapX);
    ini.setValue("math/hatGap", s.mathRender.hatGap);
    ini.setValue("math/operatorAxisShift", s.mathRender.operatorAxisShift);
    ini.setValue("math/operatorGap", s.mathRender.operatorGap);
    ini.setValue("math/fracBarGap", s.mathRender.fracBarGap);
    ini.setValue("math/sqrtIndexGap", s.mathRender.sqrtIndexGap);
    ini.setValue("math/version", kMathSettingsVersion);

    /* Устаревшие ключи прошлых версий параметров. */
    ini.remove("math/hatHeight");
    ini.remove("math/fracPartScale");
    ini.remove("math/matrixHPad");
    ini.remove("math/matrixVPad");
    ini.remove("math/delimPad");
    ini.remove("math/delimGap");
    ini.sync();
}
