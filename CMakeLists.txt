cmake_minimum_required(VERSION 3.22)
project(LumiMotion VERSION 0.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Test Concurrent Svg Multimedia)

if(MSVC_VERSION EQUAL 1950 AND Qt6Core_VERSION VERSION_EQUAL "6.8.3")
    message(WARNING "LumiMotion Release builds with MSVC 14.50 and Qt 6.8.3 can crash when opening a project. Use the MSVC v143 toolset for these releases.")
endif()

add_library(editor_core
    src/core/bitmapartwork.cpp src/core/bitmapartwork.h
    src/core/bitmapcommands.cpp
    src/core/project.cpp
    src/core/project.h
    src/core/projectstore.cpp
    src/core/projectstore.h
    src/core/projectpackage.cpp
    src/core/mediasafety.cpp
    src/core/mediasafety.h
    src/core/mediasource.cpp
    src/core/mediasource.h
    src/core/mediatools.cpp src/core/mediatools.h
    src/core/mediarelink.cpp
    src/core/svgpathimporter.cpp
    src/core/svgpathimporter.h
    src/core/editorcontroller.cpp
    src/core/editorcontroller.h
    src/core/layercommands.cpp
    src/core/timelinecommands.cpp
    src/core/brushcommands.cpp
    src/core/vectorpath.cpp
    src/core/pathanimation.cpp
    src/core/compositingcommands.cpp
    src/core/layereffects.cpp
    src/core/effectcommands.cpp
    src/core/motionblur.cpp
    src/core/keyframecommands.cpp
    src/core/recoverystore.cpp
    src/core/recoverystore.h
    src/core/positiontrack.cpp
    src/core/positiontrack.h
    src/core/textlayout.cpp src/core/textlayout.h
    src/core/easingcurve.cpp src/core/easingcurve.h
    src/core/projection.cpp
    src/core/projection.h
    src/platform/cursorwarp.cpp
    src/platform/cursorwarp.h
)
target_include_directories(editor_core PUBLIC src)
target_link_libraries(editor_core PUBLIC Qt6::Core Qt6::Gui Qt6::Concurrent Qt6::Svg)

enable_testing()
add_executable(project_tests tests/project_tests.cpp)
target_link_libraries(project_tests PRIVATE editor_core Qt6::Test)
add_test(NAME project_tests COMMAND project_tests -o project-test-results.txt,txt)

set(editor_ui_sources src/ui.qrc src/ui/focuscommitfilter.cpp src/ui/focuscommitfilter.h
    src/ui/textartwork.cpp src/ui/textartwork.h
    src/ui/fontcatalog.cpp src/ui/fontcatalog.h
    src/ui/mediatoolsinstaller.cpp src/ui/mediatoolsinstaller.h
    src/ui/audiowaveform.cpp src/ui/audiowaveform.h
    src/ui/canvascolorsampler.h
    src/ui/canvasnavigationinput.cpp src/ui/canvasnavigationinput.h
    src/ui/videoexporter.cpp src/ui/videoexporter.h src/ui/renderedmedia.h)
qt_add_executable(lumimotion src/main.cpp ${editor_ui_sources})
target_link_libraries(lumimotion PRIVATE editor_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)

if(WIN32)
    enable_language(RC)
    set_target_properties(lumimotion PROPERTIES WIN32_EXECUTABLE TRUE)
    set(lumimotion_icon "${CMAKE_CURRENT_SOURCE_DIR}/assets/branding/lumimotion-icon.ico")
    set(lumimotion_resources "${CMAKE_CURRENT_BINARY_DIR}/lumimotion.rc")
    set(lumimotion_build_toolchain "MSVC ${MSVC_VERSION}, Qt ${Qt6Core_VERSION}")
    configure_file(src/platform/lumimotion.rc.in "${lumimotion_resources}" @ONLY)
    set_property(SOURCE "${lumimotion_resources}" APPEND PROPERTY OBJECT_DEPENDS "${lumimotion_icon}")
    target_sources(lumimotion PRIVATE "${lumimotion_resources}")
endif()

add_executable(ui_tests tests/ui_tests.cpp ${editor_ui_sources})
target_link_libraries(ui_tests PRIVATE editor_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Test)
add_test(NAME ui_tests COMMAND ui_tests -o ui-test-results.txt,txt)

if(WIN32)
    add_executable(lumi_stability EXCLUDE_FROM_ALL stability-test/stability_runner.cpp ${editor_ui_sources})
    target_link_libraries(lumi_stability PRIVATE editor_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Psapi)
endif()

get_filename_component(QT_INSTALL_PREFIX "${Qt6Core_DIR}/../../.." ABSOLUTE)
set_tests_properties(ui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=software;QT_QPA_PLATFORM_PLUGIN_PATH=${QT_INSTALL_PREFIX}/plugins/platforms;QML_IMPORT_PATH=${QT_INSTALL_PREFIX}/qml;QT_MEDIA_BACKEND=ffmpeg;QT_FFMPEG_PROTOCOL_WHITELIST=file")
