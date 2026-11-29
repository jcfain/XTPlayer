QT += core gui serialport network texttospeech websockets multimedia multimediawidgets bluetooth


greaterThan(QT_MAJOR_VERSION, 4) {
    QT += widgets
}
equals(QT_MAJOR_VERSION, 5) {
    QT +=  gamepad compress
    DEFINES += BUILD_QT5=1
}
equals(QT_MAJOR_VERSION, 6) {
    QT += httpserver gamepadlegacy
    DEFINES += BUILD_QT6=1
}
CONFIG += c++17
#-DFFMPEG_DIR=/usr/local/ffmpeg/

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# XTP_COMMIT / XTP_COMMIT_DATE are stamped by CI (the exact git commit the player
# was built from) and shown in the About dialog. Local/dev builds leave them
# unset -> "unknown".
isEmpty(XTP_COMMIT): XTP_COMMIT = unknown
isEmpty(XTP_COMMIT_DATE): XTP_COMMIT_DATE = unknown
DEFINES += XTP_COMMIT=\\\"$$XTP_COMMIT\\\"
DEFINES += XTP_COMMIT_DATE=\\\"$$XTP_COMMIT_DATE\\\"

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

INCLUDEPATH += $$PWD/lib/widgets
INCLUDEPATH += $$PWD/lib/widgets/library
INCLUDEPATH += $$PWD/lib/widgets/video
INCLUDEPATH += $$PWD/lib/model
INCLUDEPATH += $$PWD/lib/model/library
INCLUDEPATH += $$PWD/lib/common

SOURCES += \
    gettextdialog.cpp \
    lib/widgets/library/LibraryItemMetadataDialog.cpp \
    lib/widgets/library/tagManager.cpp \
    lib/widgets/video/xvideographicsview.cpp \
    lib/widgets/video/xsubtitlesource.cpp \
    lib/widgets/video/xvideowidget.cpp \
    lib/widgets/video/xvideopreviewwidget.cpp \
    lib/widgets/xcombobox.cpp \
    lib/widgets/xdoublespinbox.cpp \
    lib/widgets/xspinbox.cpp \
    main.cpp \
    mainwindow.cpp \
    xtpsettings.cpp \
    noMatchingScriptDialog.cpp \
    settingsdialog.cpp \
    welcomedialog.cpp \
    addchanneldialog.cpp \
    addplaylistdialog.cpp \
    dlnascriptlinks.cpp \
    inputmapwidget.cpp \
    lib/common/dialoghandler.cpp \
    lib/common/fullscreenmodaldialog.cpp \
    lib/model/channeltablecomboboxdelegate.cpp \
    lib/model/channeltableviewmodel.cpp \
    lib/model/library/librarylistviewmodel.cpp \
    lib/model/library/librarysortfilterproxymodel.cpp \
    lib/model/library/playlistviewmodel.cpp \
    lib/widgets/library/libraryManager.cpp \
    lib/widgets/library/libraryexclusions.cpp \
    lib/widgets/library/librarywindow.cpp \
    lib/widgets/heatmapwidget.cpp \
    lib/widgets/timeline.cpp \
    lib/widgets/xwidget.cpp \
    lib/widgets/library/xlibrarylist.cpp \
    lib/widgets/video/playercontrols.cpp \
    lib/widgets/rangeslider.cpp \

HEADERS += \
    gettextdialog.h \
    lib/widgets/library/LibraryItemMetadataDialog.h \
    lib/widgets/library/tagManager.h \
    lib/widgets/video/xvideographicsview.h \
    lib/widgets/video/xsubtitlesource.h \
    lib/widgets/video/xvideowidget.h \
    lib/widgets/video/xvideopreviewwidget.h \
    lib/widgets/xcombobox.h \
    lib/widgets/xdoublespinbox.h \
    lib/widgets/xspinbox.h \
    mainwindow.h \
    xtpsettings.h \
    noMatchingScriptDialog.h \
    settingsdialog.h \
    welcomedialog.h \
    addchanneldialog.h \
    addplaylistdialog.h \
    dlnascriptlinks.h \
    inputmapwidget.h \
    lib/common/dialoghandler.h \
    lib/common/fullscreenmodaldialog.h \
    lib/model/channeltablecomboboxdelegate.h \
    lib/model/channeltableviewmodel.h \
    lib/model/library/librarylistviewmodel.h \
    lib/model/library/librarysortfilterproxymodel.h \
    lib/model/library/playlistviewmodel.h \
    lib/widgets/library/libraryManager.h \
    lib/widgets/library/libraryexclusions.h \
    lib/widgets/library/librarywindow.h \
    lib/widgets/heatmapwidget.h \
    lib/widgets/timeline.h \
    lib/widgets/xwidget.h \
    lib/widgets/library/xlibrarylist.h \
    lib/widgets/video/playercontrols.h \
    lib/widgets/rangeslider.h \

equals(QT_MAJOR_VERSION, 6) {
HEADERS += \
    lib/widgets/video/videohandler.h
SOURCES += \
    lib/widgets/video/videohandler.cpp
}
FORMS += \
    dlnascriptlinks.ui \
    lib/widgets/library/libraryexclusions.ui \
    mainwindow.ui \
    settings.ui \
    welcomedialog.ui


CONFIG(debug, debug|release) {
    DESTDIR = $$shell_path($$OUT_PWD/debug)
    LIBS += -L$$PWD/../../XTEngine/build-debug/debug -lxtengine
} else:CONFIG(release, debug|release): {
    DESTDIR = $$shell_path($$OUT_PWD/release)
    LIBS += -L$$PWD/../../XTEngine/build-release/release -lxtengine
}
# NOTE: do NOT set OBJECTS_DIR/MOC_DIR/RCC_DIR/UI_DIR here. qmake's default
# already puts object files and moc/rcc/uic generated sources in the build
# root (OUT_PWD), NOT in $$DESTDIR (release/) - which is what gets shipped.
# An ABSOLUTE OBJECTS_DIR (e.g. $$shell_path($$OUT_PWD)) breaks qmake on
# Windows: createResponseFile() prepends output_dir to OBJECTS_DIR, so an
# absolute path doubles up ("D:/a/.../build-release/D:/a/.../build-release/
# object_script...") and qmake exits 1. Leave them at the default.
INCLUDEPATH += $$PWD/../../XTEngine/src
DEPENDPATH += $$PWD/../../XTEngine/src

unix:!mac {
    #QMAKE_RPATHDIR += ../lib
    CONFIG(debug, debug|release) {
        #LIBS += -L$$PWD/../../XTEngine/build/debug -lxtengine
        equals(QT_MAJOR_VERSION, 5) {
            LIBS += -L$$PWD/../../HttpServer/src/build/debug -lhttpServer
        }
    }
    else:CONFIG(release, debug|release): {
        #LIBS += -L$$PWD/../../XTEngine/build/release -lxtengine
        equals(QT_MAJOR_VERSION, 5) {
            LIBS += -L$$PWD/../../HttpServer/src/build/release -lhttpServer
        }
    }
}
unix:mac {
    # Build as a proper .app bundle so macOS grants Bluetooth (TCC) permission.
    # CoreBluetooth (QtBluetooth) requires NSBluetoothAlwaysUsageDescription in the
    # Info.plist, otherwise QLowEnergyController reports AccessDenied and BLE fails.
    # This also produces release/XTPlayer.app, which mac_release_deploy.sh expects.
    macosx_bundle
    QMAKE_INFO_PLIST = $$PWD/Info.plist

#    #INCLUDEPATH += $$QT.core.libs/QtCompress.framework/Versions/5/Headers
#    QMAKE_LFLAGS += -F$$QT.core.libs
##    RPATHDIR *= @loader_path/../Frameworks
##    QMAKE_RPATHDIR += @executable_path/../lib /usr/lib
##    QMAKE_RPATHDIR += @loader_path/../Frameworks
#    themes.files = $$PWD/themes
#    themes.path = Contents/MacOS
#    QMAKE_BUNDLE_DATA += themes;
#    images.files = $$PWD/images
#    images.path = Contents/MacOS
#    QMAKE_BUNDLE_DATA += images;
#    #LIBS += -framework QtCompress
    QMAKE_APPLE_DEVICE_ARCHS = arm64 x86_64
    CONFIG(debug, debug|release) {
        equals(QT_MAJOR_VERSION, 5) {
            #LIBS += -L$$PWD/../../XTEngine/build/debug -lxtengine
            LIBS += -L$$PWD/../../HttpServer/src/build/debug -lhttpServer
        }

        greaterThan(QT_MAJOR_VERSION, 5) {
            #LIBS += -L$$PWD/../../XTEngine/build/debug -lxtengine
        }
    }
    else:CONFIG(release, debug|release): {
        equals(QT_MAJOR_VERSION, 5) {
            #LIBS += -L$$PWD/../../XTEngine/build/release -lxtengine
            LIBS += -L$$PWD/../../HttpServer/src/build/release -lhttpServer
        }

        greaterThan(QT_MAJOR_VERSION, 5) {
            #LIBS += -L$$PWD/../../XTEngine/build/release -lxtengine
        }
    }

    # @loader_path/../Frameworks only: qmake already adds
    # @executable_path/../Frameworks automatically for framework targets
    # (adding it here too triggers "ld: warning: duplicate -rpath").
    RPATHDIR *= @loader_path/../Frameworks
    # -Wl (not -W1), trailing SLASH not comma (clang splits -Wl on commas -
    # a comma would make ld see NAME as a bogus input file).
    QMAKE_LFLAGS_SONAME = -Wl,-install_name,@rpath/
    # Force the deployment target: qmake's mkspec default overrides the
    # MACOSX_DEPLOYMENT_TARGET env var. 14.4 = Qt 6.12's official macOS
    # binaries' minimum (ld warns "built for newer version 14.4" when
    # linking a lower target against them), and dyld refuses to load a
    # dylib whose minimum exceeds the host OS - so 14.4 is the app's true
    # floor.
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 14.4
    isEmpty(QMAKE_LFLAGS_RPATH): QMAKE_LFLAGS_RPATH=-Wl,-rpath,
    for(R,RPATHDIR) {
        QMAKE_LFLAGS *= \'$${QMAKE_LFLAGS_RPATH}$$R\'
    }
    ICON = $$PWD/images/icons/XTP-icon.icns
}
win32{
    #LIBS += -L$$QT.core.libs -lQtAV1 -lQtAVWidgets1
    build_pass: CONFIG(debug, debug|release) {
        #DESTDIR = $$shell_path($$OUT_PWD/debug)
        #LIBS += -L$$PWD/../../XTEngine/build/debug -lXTEngine

        equals(QT_MAJOR_VERSION, 5) {
            LIBS += -L$$PWD/../../HttpServer/build/debug -lhttpServer
            INCLUDEPATH += $$PWD/../../HttpServer/build/debug
            LIBS += -L$$PWD/../../zlib-1.3.1/build/Desktop_Qt_5_15_2_MinGW_64_bit-Debug -lzlib
        }
    }
    else:build_pass:CONFIG(release, debug|release): {
        #DESTDIR = $$shell_path($$OUT_PWD/release)
        #LIBS += -L$$PWD/../../XTEngine/build/release -lXTEngine

        equals(QT_MAJOR_VERSION, 5) {
            LIBS += -L$$PWD/../../HttpServer/build/release -lhttpServer
            INCLUDEPATH += $$PWD/../../HttpServer/build/release
            LIBS += -L$$PWD/../../zlib-1.3.1/build/Desktop_Qt_5_15_2_MinGW_64_bit-Release -lzlib
        }
    }
    equals(QT_MAJOR_VERSION, 5) {
        INCLUDEPATH += $$PWD/../../HttpServer/src
    }
    RC_FILE = XTPlayer.rc
}

equals(QT_MAJOR_VERSION, 5) {
    include($$PWD/../../HttpServer/3rdparty/qtpromise/qtpromise.pri)
}
#mkspecs_features.files    = $$PWD/qss/default.qss
#mkspecs_features.path     = $$OUT_PWD/qss
#INSTALLS                  += mkspecs_features

#https://stackoverflow.com/questions/19066593/copy-a-file-to-build-directory-after-compiling-project-with-qt
#copydata.commands = $(COPY_DIR) \"$$shell_path($$PWD\\qss\\)\" \"$$shell_path($$OUT_PWD)\"
#first.depends = $(first) copydata
#export(first.depends)
#export(copydata.commands)
#QMAKE_EXTRA_TARGETS += first copydata

#execute script
#mypackagerule.target = mypackagerule
#mypackagerule.command = exec my_package_script.sh
#QMAKE_EXTRA_TARGETS += mypackagerule

# --- i18n / translations ---
# Translators: add new languages by appending another .ts file here, e.g.
#   TRANSLATIONS += translations/xtplayer_de.ts
# then run `lupdate src/XTPlayer.pro` to regenerate the .ts and translate it
# with Qt Linguist. The lrelease rule below compiles every .ts to .qm into
# $$DESTDIR/translations/ at build time.
TRANSLATIONS += translations/xtplayer_zh_CN.ts

qtPrepareTool(LRELEASE, lrelease)
!isEmpty(LRELEASE) {
    # Compile each .ts -> .qm directly into $$DESTDIR/translations/.
    # lrelease does NOT create the output directory on Windows/MinGW (the
    # "creates it if missing" behavior is Unix-only), so mkdir -p it first -
    # otherwise lrelease fails with "cannot find the path specified". The
    # recipe runs through POSIX sh (Git Bash) on Windows, so mkdir -p works.
    lrelease.name       = LRELEASE
    lrelease.input      = TRANSLATIONS
    lrelease.output     = $$shell_path($$DESTDIR/translations)/${QMAKE_FILE_BASE}.qm
    lrelease.commands   = mkdir -p $$shell_path($$DESTDIR/translations) && $$LRELEASE ${QMAKE_FILE_IN} -qm ${QMAKE_FILE_OUT}
    lrelease.CONFIG    += no_link target_predeps
    lrelease.variable_out = QM_FILES
    QMAKE_EXTRA_COMPILERS += lrelease
} else {
    message("lrelease not found - .qm translation files will NOT be generated. Install Qt Linguist tools or run lrelease manually on translations/xtplayer_zh_CN.ts")
}

# Copy themes + www into DESTDIR on every build. The www dir is wiped first so
# that regenerated (content-hashed) Angular bundles don't accumulate stale files
# in the build dir: `cp -R` alone only adds/overwrites and never deletes, so old
# bundles (e.g. main-XXXX.js / styles-XXXX.css) would linger and the served page
# could go stale. Wiping makes $$DESTDIR/www an exact mirror of the source.
# themes/ is wiped the same way: copying into an EXISTING dir nests the source
# inside it (xcopy: themes/themes/...), so the copy must be idempotent.
win32 {
    # rm -rf (not `rmdir /s /q`): works under BOTH cmd.exe (Qt's MinGW
    # ships rm.exe) and Git Bash / MSYS shells, where mingw32-make runs
    # recipes through POSIX sh and `rmdir /s /q` fails.
    rmDir = rm -rf
    copydata.commands = $$rmDir $$shell_path($$DESTDIR/themes) && $(COPY_DIR) $$shell_path($$PWD/themes) $$shell_path($$DESTDIR/themes) && $$rmDir $$shell_path($$DESTDIR/www) && $(COPY_DIR) $$shell_path($$PWD/../../XTEngine/src/www) $$shell_path($$DESTDIR)
} else {
    rmDir = rm -rf
    copydata.commands = $$rmDir $$DESTDIR/themes && $(COPY_DIR) $$PWD/themes $$DESTDIR && $$rmDir $$DESTDIR/www && $(COPY_DIR) $$PWD/../../XTEngine/src/www $$DESTDIR
}
first.depends = $(first) copydata
export(first.depends)
export(copydata.commands)
QMAKE_EXTRA_TARGETS += first copydata

# defineTest(copyToDestDir) {
#     files = $$1
#     dir = $$2
#     # replace slashes in destination path for Windows
#     win32:dir ~= s,/,\\,g

#     for(file, files) {
#         # replace slashes in source path for Windows
#         win32:file ~= s,/,\\,g

#         QMAKE_POST_LINK += $$QMAKE_COPY_DIR $$shell_quote($$file) $$shell_quote($$dir) $$escape_expand(\\n\\t)
#     }

#     export(QMAKE_POST_LINK)
# }

# copyToDestDir($$PWD/../../XTEngine/src/www, $$DESTDIR)
# copyToDestDir($$PWD/themes, $$DESTDIR)

#QMAKE_EXTRA_TARGETS += foo bar
#foo.target = $$shell_path($$DESTDIR/themes)
#foo.commands = $(MKDIR) $$shell_path($$DESTDIR/themes)
#bar.target = $$OUT_PWD/newFolder/file
#bar.commands = $(COPY_DIR) $$shell_path($$PWD/themes/default.qss)
#bar.depends = foo

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

DISTFILES += \
    qss/default.qss

RESOURCES += \
    icons.qrc

