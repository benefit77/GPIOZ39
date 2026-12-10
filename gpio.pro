QT += widgets

CONFIG += c++17
QMAKE_CXXFLAGS += -Wall -Wextra

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    linux_watchdog.cpp \
    main.cpp \
    gpiotestwindow.cpp \
    z39_gpio.cpp

HEADERS += \
    gpiotestwindow.h \
    linux_watchdog.h \
    sio_gpio.h \
    z39_gpio.h

RESOURCES += \
    fonts.qrc

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
