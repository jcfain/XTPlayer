#include "xtpsettings.h"
#include "lib/handler/settingshandler.h"

const QString XTPSettings::XTPVersion = SettingsHandler::XTEVersion;
const int XTPSettings::XTPVersionMajor = SettingsHandler::XTEVersionMajor;
const int XTPSettings::XTPVersionMinor = SettingsHandler::XTEVersionMinor;
const int XTPSettings::XTPVersionRevision = SettingsHandler::XTEVersionRevision;
const QString XTPSettings::XTPBuildTimeStamp = SettingsHandler::buildTimeStampFromMacros(__DATE__, __TIME__);
const QString XTPSettings::XTPVersionTimeStamp = QString(XTPVersion +" %1").arg(XTPBuildTimeStamp);
// XTP_COMMIT / XTP_COMMIT_DATE are stamped by CI with the exact git commit the
// player was built from (SHA + author date), shown in the About dialog.
// Local/dev builds leave them unset -> "unknown".
#ifndef XTP_COMMIT
#define XTP_COMMIT "unknown"
#endif
#ifndef XTP_COMMIT_DATE
#define XTP_COMMIT_DATE "unknown"
#endif
const QString XTPSettings::XTPCommit = QString::fromUtf8(XTP_COMMIT);
const QString XTPSettings::XTPCommitDate = QString::fromUtf8(XTP_COMMIT_DATE);

XTPSettings::XTPSettings() {}

void XTPSettings::save(QSettings* settingsToSaveTo) {
    LogHandler::Debug("Saving XTP settings");
    if(!settingsToSaveTo)
        settingsToSaveTo = getSettings();
    settingsToSaveTo->setValue("selectedTheme", m_selectedTheme);
    settingsToSaveTo->setValue("rememberWindowsSettings", m_rememberWindowsSettings);
    settingsToSaveTo->setValue("libraryWindowOpen", m_libraryWindowOpen);
    settingsToSaveTo->setValue("disableTimeLinePreview", m_disableTimeLinePreview);
    settingsToSaveTo->setValue("hideMediaWithoutFunscripts", m_hideMediaWithoutFunscripts);
    settingsToSaveTo->setValue("heatmapDisabled", m_heatmapDisabled);
    settingsToSaveTo->setValue("fullscreenUIOnlyMouseover", m_fullscreenUIOnlyMouseover);
    settingsToSaveTo->setValue("language", m_language);


    QList<QVariant> splitterPos;
    int i = 0;
    foreach(auto pos, m_mainWindowSplitterPos)
    {
        if(i==2)//Bandaid. Dont store over two.
            break;
        splitterPos.append(pos);
        i++;
    }
    settingsToSaveTo->setValue("mainWindowPos", splitterPos);

    settingsToSaveTo->sync();
    //SettingsHandler::Save(settingsToSaveTo);
    LogHandler::Debug("Save complete");
}

void XTPSettings::load(QSettings* settingsToLoadFrom) {
    if(!settingsToLoadFrom)
        settingsToLoadFrom = getSettings();

    m_selectedTheme = settingsToLoadFrom->value("selectedTheme").toString();
    // Bundled-theme fallback. In an AppImage, applicationDirPath() is the
    // mount root, but themes are bundled under usr/bin/ - the APPDIR env var
    // (set by the AppImage runtime) points at the mount, so reach them via
    // usr/bin/. A persisted selectedTheme from another machine/build is
    // validated by the QFile::exists() check and falls back here.
    QString themeBaseDir = QCoreApplication::applicationDirPath();
    QString appDirEnv = QString::fromLocal8Bit(qgetenv("APPDIR"));
    if(!appDirEnv.isEmpty())
        themeBaseDir = appDirEnv + "/usr/bin";
    m_selectedTheme = m_selectedTheme.isEmpty() || !QFile::exists(m_selectedTheme) ? themeBaseDir + "/themes/dark.css" : m_selectedTheme;
    m_xwindowPos = settingsToLoadFrom->value("xwindowPos").toPoint();
    m_xwindowSize = settingsToLoadFrom->value("xwindowSize").toSize();
    m_xLibraryPos = settingsToLoadFrom->value("xLibraryWindowPos").toPoint();
    m_xLibrarySize = settingsToLoadFrom->value("xLibraryWindowSize").toSize();
    m_rememberWindowsSettings = settingsToLoadFrom->value("rememberWindowsSettings").toBool();
    m_libraryWindowOpen = settingsToLoadFrom->value("libraryWindowOpen").toBool();
    m_disableTimeLinePreview = settingsToLoadFrom->value("disableTimeLinePreview"
#if defined(Q_OS_LINUX)
                                                         , true
#endif
                                                         ).toBool();
    m_hideMediaWithoutFunscripts = settingsToLoadFrom->value("hideMediaWithoutFunscripts").toBool();
    m_heatmapDisabled = settingsToLoadFrom->value("heatmapDisabled").toBool();
    m_fullscreenUIOnlyMouseover = settingsToLoadFrom->value("fullscreenUIOnlyMouseover").toBool();
    m_language = settingsToLoadFrom->value("language", QStringLiteral("en")).toString();
    if(m_language.isEmpty())
        m_language = QStringLiteral("en");

    auto splitterSizes = settingsToLoadFrom->value("mainWindowPos").toList();
    if(splitterSizes.isEmpty()) {
        splitterSizes.append(398);
        splitterSizes.append(782);
    }
    int i = 0;
    m_mainWindowSplitterPos.clear();
    foreach (auto splitterPos, splitterSizes)
    {
        if(i==2)//Bandaid. Dont store over two.
            break;
        m_mainWindowSplitterPos.append(splitterPos.value<int>());
        i++;
    }
}

bool XTPSettings::exportToFile(QString file, QSettings::Format format)
{
    save();
    return SettingsHandler::Export(file, format);
    // QSettings settingsExport(file, format);
    // settingsExport.clear();
    // save();
    // SettingsHandler::Save();
    // SettingsHandler::copy(SettingsHandler::getSettings(), &settingsExport);
    // settingsExport.sync();
    // return true;
}

bool XTPSettings::importFromFile(QString file, QSettings::Format format)
{
    return SettingsHandler::Import(file, format);
    // if(!QFile::exists(file)) {
    //     LogHandler::Error("Invalid path when importing settings");
    //     return false;
    // }
    // QSettings settingsToImportFrom(file, format);
    // QSettings* currentSettings = SettingsHandler::getSettings();
    // currentSettings->clear();
    // load(&settingsToImportFrom);
    // save();
    // SettingsHandler::Load(&settingsToImportFrom);
    // SettingsHandler::Save();
    // SettingsHandler::setSaveOnExit(false);
    // return true;
}


QString XTPSettings::getSelectedTheme()
{
    QMutexLocker locker(&m_mutex);
    return m_selectedTheme;
}
void XTPSettings::setSelectedTheme(QString value)
{
    QMutexLocker locker(&m_mutex);
    m_selectedTheme = value;
}

QList<int> XTPSettings::getMainWindowSplitterPos()
{
    QMutexLocker locker(&m_mutex);
    return m_mainWindowSplitterPos;
}
void XTPSettings::setMainWindowSplitterPos(QList<int> value)
{
    QMutexLocker locker(&m_mutex);
    m_mainWindowSplitterPos = value;
}

void XTPSettings::setXWindowPosition(QPoint position) {
    m_xwindowPos = position;
}
QPoint XTPSettings::getXWindowPosition() {
    return m_xwindowPos;
}
void XTPSettings::setXWindowSize(QSize size) {
    m_xwindowSize = size;
}
QSize XTPSettings::getXWindowSize() {
    return m_xwindowSize;
}
void XTPSettings::setLibraryWindowPosition(QPoint position) {
    m_xLibraryPos = position;
}
QPoint XTPSettings::getLibraryWindowPosition() {
    return m_xLibraryPos;
}
void XTPSettings::setLibraryWindowSize(QSize size) {
    m_xLibrarySize = size;
}
QSize XTPSettings::getLibraryWindowSize() {
    return m_xLibrarySize;
}

void XTPSettings::setHideMediaWithoutFunscripts(bool enabled) {
    m_hideMediaWithoutFunscripts = enabled;
    emit SettingsHandler::instance()->settingsChanged(true);
}
bool XTPSettings::getHideMediaWithoutFunscripts() {
    return m_hideMediaWithoutFunscripts;
}

void XTPSettings::resetWindowSize() {
    setXWindowPosition({0,0});
    setXWindowSize({0,0});
    setLibraryWindowPosition({0,0});
    setLibraryWindowSize({0,0});
    m_mainWindowSplitterPos.clear();
}

void XTPSettings::setRememberWindowsSettings(bool enabled) {
    m_rememberWindowsSettings = enabled;
    emit SettingsHandler::instance()->settingsChanged(true);
}
bool XTPSettings::getRememberWindowsSettings() {
    return m_rememberWindowsSettings;
}

void XTPSettings::setLibraryWindowOpen(bool open) {
    m_libraryWindowOpen = open;
}
bool XTPSettings::getLibraryWindowOpen() {
    return m_libraryWindowOpen;
}

void XTPSettings::setDisableTimeLinePreview(bool enabled) {
    m_disableTimeLinePreview = enabled;
    emit SettingsHandler::instance()->settingsChanged(true);
}
bool XTPSettings::getDisableTimeLinePreview() {
   return m_disableTimeLinePreview;
}

void XTPSettings::setHeatmapDisabled(bool checked) {
    m_heatmapDisabled = checked;
    emit SettingsHandler::instance()->settingsChanged(true);
}

bool XTPSettings::getHeatmapDisabled() {
    return m_heatmapDisabled;
}

void XTPSettings::setFullScreenUIOnlyOnMouseOver(bool checked)
{
    m_fullscreenUIOnlyMouseover = checked;
    emit SettingsHandler::instance()->settingsChanged(true);
}

bool XTPSettings::getFullScreenUIOnlyOnMouseOver()
{
    return m_fullscreenUIOnlyMouseover;
}

double XTPSettings::voiceVolume()
{
    return getSettings()->value("voiceVolume", 0.5).toDouble();
}

void XTPSettings::setVoiceVolume(double value)
{
    getSettings()->setValue("voiceVolume", value);
}

double XTPSettings::voicePitch()
{
    return getSettings()->value("voicePitch", 0.0).toDouble();
}

void XTPSettings::setVoicePitch(double value)
{
    getSettings()->setValue("voicePitch", value);
}

double XTPSettings::voiceRate()
{
    return getSettings()->value("voiceRate", 0.0).toDouble();
}

void XTPSettings::setVoiceRate(double value)
{
    getSettings()->setValue("voiceRate", value);
}

QString XTPSettings::voiceName()
{
    return getSettings()->value("voiceName").toString();
}

void XTPSettings::setVoiceName(QString value)
{
    getSettings()->setValue("voiceName", value);
}

QString XTPSettings::getLanguage()
{
    QMutexLocker locker(&m_mutex);
    return m_language;
}

void XTPSettings::setLanguage(QString value)
{
    QMutexLocker locker(&m_mutex);
    m_language = value;
}

//Private
QSettings* XTPSettings::getSettings() {
    return SettingsHandler::getSettings();
}
QString XTPSettings::m_selectedTheme;
QSize XTPSettings::m_xwindowSize = {0,0};
QPoint XTPSettings::m_xwindowPos = {0,0};
QSize XTPSettings::m_xLibrarySize = {0,0};
QPoint XTPSettings::m_xLibraryPos = {0,0};
QList<int> XTPSettings::m_mainWindowSplitterPos;

bool XTPSettings::m_rememberWindowsSettings;
bool XTPSettings::m_libraryWindowOpen;
bool XTPSettings::m_disableTimeLinePreview;
bool XTPSettings::m_hideMediaWithoutFunscripts;
bool XTPSettings::m_heatmapDisabled;
QString XTPSettings::m_language = QStringLiteral("en");
QMutex XTPSettings::m_mutex;
