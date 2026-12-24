# SPDX-License-Identifier: GPL-3.0-or-later
add_library(electricity_lib STATIC mainwindow.cpp mainwindow.h theme.cpp theme.h appsetup.cpp appsetup.h
    language.cpp language.h settings.cpp settings.h
    aboutdialog.cpp aboutdialog.h languagedialog.cpp languagedialog.h svgpixmap.cpp svgpixmap.h palettewidget.cpp palettewidget.h
    editcommands.cpp editcommands.h sceneitems.cpp sceneitems.h editorscene.cpp editorscene.h handpoints.cpp handpoints.h
    canvasview.cpp canvasview.h propertiespanel.cpp propertiespanel.h resultspanel.cpp resultspanel.h sectiontext.cpp sectiontext.h partslisttext.cpp partslisttext.h
    panelprint.cpp panelprint.h partslistpanel.cpp partslistpanel.h diagrampanel.cpp diagrampanel.h filesuffix.cpp filesuffix.h
    diagramtext.cpp diagramtext.h diagramdrawing.cpp diagramdrawing.h diagramprint.cpp diagramprint.h
    currenttext.cpp currenttext.h eventtext.cpp eventtext.h qtstrings.cpp actiongate.h
    tutorialtext.cpp tutorialtext.h tutorialpanel.cpp tutorialpanel.h tutorialcontroller.cpp
    tutorialcontroller.h ringoverlay.cpp ringoverlay.h)
target_link_libraries(electricity_lib PUBLIC panelcore Qt6::Widgets Qt6::Svg Qt6::PrintSupport)
qt_add_resources(electricity_lib "fonts" PREFIX "/fonts"
    BASE "${PROJECT_SOURCE_DIR}/resources/fonts"
    FILES "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans.ttf"
          "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans-Bold.ttf")
set_source_files_properties("${PROJECT_SOURCE_DIR}/LICENSE" PROPERTIES QT_RESOURCE_ALIAS GPL-3.0.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/licenses/LGPL-3.0.txt" PROPERTIES QT_RESOURCE_ALIAS LGPL-3.0.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/fonts/LICENSE-DejaVu.txt" PROPERTIES QT_RESOURCE_ALIAS DejaVu.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/licenses/qt-third-party.txt" PROPERTIES QT_RESOURCE_ALIAS qt-third-party.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/licenses/linux-libraries.txt" PROPERTIES QT_RESOURCE_ALIAS linux-libraries.txt)
qt_add_resources(electricity_lib "licenses" PREFIX "/licenses"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES "${PROJECT_SOURCE_DIR}/LICENSE"
          "${PROJECT_SOURCE_DIR}/resources/licenses/LGPL-3.0.txt"
          "${PROJECT_SOURCE_DIR}/resources/fonts/LICENSE-DejaVu.txt"
          "${PROJECT_SOURCE_DIR}/resources/licenses/qt-third-party.txt"
          "${PROJECT_SOURCE_DIR}/resources/licenses/linux-libraries.txt")
qt_add_resources(electricity_lib "pictures" PREFIX "/" BASE "${PROJECT_SOURCE_DIR}/resources"
    FILES "${PROJECT_SOURCE_DIR}/resources/svg/devices/breaker-1p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/breaker-2p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/breaker-3p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/breaker-4p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/rcd-2p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/rcd-4p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/switch-disconnector-1p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/switch-disconnector-2p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/switch-disconnector-3p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/switch-disconnector-4p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/rcbo-1pn.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/voltage-relay-1pn.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/device-back.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/enclosure-12.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/enclosure-24.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/enclosure-36.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/nbar.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/pebar.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/comb-1p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/supply-1p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/devices/supply-3p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/ceiling-lamp.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/socket.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/single-socket.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/kettle.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/washing-machine.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/refrigerator.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/tv.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/microwave.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/air-conditioner.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/water-heater.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/heater.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/iron.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/hair-dryer.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/vacuum-cleaner.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/oven.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/dishwasher.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/computer.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/cooktop.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/cooktop-3p.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/pump.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/loads/floor-heating.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/undo.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/redo.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/wire.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/hand-wire.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/pause.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/surge.svg"
          "${PROJECT_SOURCE_DIR}/resources/svg/ui/burned.svg")

qt_add_executable(electricity WIN32 main.cpp)
target_link_libraries(electricity PRIVATE electricity_lib)
if(WIN32)
    # The executable's icon is made from the same SVG as the window icon.
    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/electricity.ico
        COMMAND makeico ${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg
                ${CMAKE_CURRENT_BINARY_DIR}/electricity.ico
        DEPENDS makeico ${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg
        VERBATIM)
    configure_file(electricity.rc.in ${CMAKE_CURRENT_BINARY_DIR}/electricity.rc @ONLY)
    target_sources(electricity PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/electricity.rc)
    set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/electricity.rc PROPERTIES
        OBJECT_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/electricity.ico)
endif()
# Release binary carries its own C++ runtime (ADR 0019).
target_link_options(electricity PRIVATE
    "$<$<AND:$<CXX_COMPILER_ID:GNU>,$<CONFIG:Release>>:-static-libstdc++;-static-libgcc>")
# Qt links its Wayland helper plugins by default; without the Wayland platform
# plugin they are dead weight that adds libwayland-* runtime dependencies.
# The default image format, icon engine and EglFS plugins are unused in F01 and
# would add codecs and their license notices; pictures are rendered with QSvgRenderer,
# so qsvg/qsvgicon are not needed either.
qt_import_plugins(electricity EXCLUDE_BY_TYPE
    wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration
    imageformats iconengines egldeviceintegrations)
set_target_properties(electricity PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

qt_add_translations(TARGETS electricity_lib
    SOURCE_TARGETS electricity_lib electricity panelcore
    TS_FILES ${PROJECT_SOURCE_DIR}/translations/electricity_ru.ts
             ${PROJECT_SOURCE_DIR}/translations/electricity_kk.ts
    PLURALS_TS_FILE ${PROJECT_SOURCE_DIR}/translations/electricity_en.ts)
