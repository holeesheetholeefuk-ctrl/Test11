HEADERS += $$PWD/lib/BlockArray.h \
    $$PWD/lib/CharacterColor.h \
    $$PWD/lib/Character.h \
    $$PWD/lib/ColorScheme.h \
    $$PWD/lib/ColorTables.h \
    $$PWD/lib/DefaultTranslatorText.h \
    $$PWD/lib/Emulation.h \
    $$PWD/lib/ExtendedDefaultTranslator.h \
    $$PWD/lib/Filter.h \
    $$PWD/lib/History.h \
    $$PWD/lib/HistorySearch.h \
    $$PWD/lib/KeyboardTranslator.h \
    $$PWD/lib/konsole_wcwidth.h \
    $$PWD/lib/LineFont.h \
    $$PWD/lib/Pty.h \
    $$PWD/lib/ProcessInfo.h \
    $$PWD/lib/Screen.h \
    $$PWD/lib/ScreenWindow.h \
    $$PWD/lib/Session.h \
    $$PWD/lib/ShellCommand.h \
    $$PWD/lib/TerminalCharacterDecoder.h \
    $$PWD/lib/TerminalDisplay.h \
    $$PWD/lib/tools.h \
    $$PWD/lib/Vt102Emulation.h \
    $$PWD/lib/mac-vkcode.h \
    $$PWD/lib/ksession.h \

SOURCES += $$PWD/lib/BlockArray.cpp \
    $$PWD/lib/ColorScheme.cpp \
    $$PWD/lib/Emulation.cpp \
    $$PWD/lib/Filter.cpp \
    $$PWD/lib/History.cpp \
    $$PWD/lib/HistorySearch.cpp \
    $$PWD/lib/KeyboardTranslator.cpp \
    $$PWD/lib/konsole_wcwidth.cpp \
    $$PWD/lib/ProcessInfo.cpp \
    $$PWD/lib/Pty.cpp \
    $$PWD/lib/Screen.cpp \
    $$PWD/lib/ScreenWindow.cpp \
    $$PWD/lib/Session.cpp \
    $$PWD/lib/ShellCommand.cpp \
    $$PWD/lib/TerminalCharacterDecoder.cpp \
    $$PWD/lib/TerminalDisplay.cpp \
    $$PWD/lib/tools.cpp \
    $$PWD/lib/Vt102Emulation.cpp \
    $$PWD/lib/ksession.cpp

HEADERS += $$PWD/lib/winposix.h
DEFINES += NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE
