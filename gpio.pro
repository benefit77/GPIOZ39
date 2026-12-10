QT += widgets

CONFIG += c++17

msvc {
    QMAKE_CXXFLAGS += /W3
} else {
    QMAKE_CXXFLAGS += -Wall -Wextra
}

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    main.cpp \
    gpiotestwindow.cpp

HEADERS += \
    gpiotestwindow.h \
    sio_gpio.h \
    z39_device.h

unix {
    SOURCES += z39_device_linux.cpp
}

win32 {
    DEFINES += NOMINMAX WIN32_LEAN_AND_MEAN
    SOURCES += z39_device_windows.cpp
    QMAKE_LFLAGS += /MANIFESTUAC:\"level=\'requireAdministrator\' uiAccess=\'false\'\"
    DESTDIR = $$OUT_PWD/bin

    # MSYS2 uses a POSIX shell for generated makefiles.
    !isEmpty(MSYSTEM): QMAKE_COPY = cp -f

    contains(QT_ARCH, x86_64)|contains(QT_ARCH, x86-64) {
        Z39_WIN_RUNTIME = $$PWD/windows/runtime/x64
        Z39_WIN_DLLS = libIoPortx64.dll Wbhwdoct64.dll WBHWDOCT64.sys
    } else {
        Z39_WIN_RUNTIME = $$PWD/windows/runtime/x86
        Z39_WIN_DLLS = libIoPortx86.dll Wbhwdoct.dll WBHWDOCT.sys
    }

    for(Z39_WIN_FILE, Z39_WIN_DLLS) {
        QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$Z39_WIN_RUNTIME/$$Z39_WIN_FILE)\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    }
}

RESOURCES += \
    fonts.qrc

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
