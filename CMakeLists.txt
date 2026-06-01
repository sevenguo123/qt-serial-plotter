cmake_minimum_required(VERSION 3.19)
project(SerialPlot LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets  PrintSupport LinguistTools SerialPort)

qt_standard_project_setup()

qt_add_executable(SerialPlot
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    qcustomplot.cpp qcustomplot.h
    SerialSettingsDialog.ui
    SerialSettingsDialog.cpp
    SerialSettingsDialog.h
)

qt_add_translations(
    TARGETS SerialPlot
    TS_FILES SerialPlot_zh_CN.ts
)
target_include_directories(SerialPlot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SerialPlot
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt6::PrintSupport
        Qt6::SerialPort
)

include(GNUInstallDirs)

install(TARGETS SerialPlot
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET SerialPlot
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
