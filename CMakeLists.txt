cmake_minimum_required(VERSION 3.20)

project(gxde-ai-see
    VERSION 1.0.8
    DESCRIPTION "GXDE AI See - 小埃同学"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network DBus Svg Qml Quick QuickControls2 WebEngineQuick WebChannel)
find_package(Qt6 OPTIONAL_COMPONENTS WaylandClient WaylandScannerTools)
find_package(GxdeBerneseQt6 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XCB QUIET xcb)
pkg_check_modules(XCB_XFIXES QUIET xcb-xfixes)
pkg_check_modules(DTK2WIDGET REQUIRED dtk2widget)
pkg_check_modules(DTK6GUI REQUIRED dtk6gui)
pkg_check_modules(ICU REQUIRED icu-i18n icu-uc)
find_package(LayerShellQt QUIET)

set(GXDE_AI_SEE_SOURCES
    src/main.cpp
    src/translation_loader/translation_loader.cc
    src/translation_loader/translation_loader.h
    translations/translations.qrc
    src/app.cpp
    src/config.cpp
    src/staging/stagingmodel.cpp
    src/portal/portalclient.cpp
    src/portal/portalsession.cpp
    src/portal/taskwindows.cpp
    src/factory/linktools.cpp
    src/factory/contentclassifier.cpp
    src/factory/factoryactions.cpp
    src/dialogs/flowlayout.cpp
    src/dialogs/segmentdialog.cpp
    src/dialogs/speechdialog.cpp
    src/actions/downloader.cpp
    src/actions/texttools.cpp
    src/todo/todomodel.cpp
    src/todo/todowindow.cpp
    src/chat/aicore.cpp
    src/chat/aicoreaccounts.cpp
    src/chat/chatclient.cpp
    src/chat/gxdeskill.cpp
    src/chat/memorycontext.cpp
    src/chat/memorymanager.cpp
    src/chat/chattitler.cpp
    src/chat/webchatwindow.cpp
    src/chat/chatbridge.cpp
    src/chat/chatattachments.cpp
    src/chat/chattheme.cpp
    src/ui/mimedroparea.cpp
    src/ui/pointertravel.cpp
    src/portal/dragwatcher.cpp
    src/ui/portalpainters.cpp
    src/ui/portalpanel.cpp
    src/ui/ukuiwindow.cpp
    src/ui/aboutdialog.cpp
)

add_executable(gxde-ai-see ${GXDE_AI_SEE_SOURCES})

# GXDE system bridge: bounded CLI and stdio MCP interface, packaged separately.
add_executable(gxde-ai-controller src/controller/main.cpp)
target_link_libraries(gxde-ai-controller PRIVATE Qt6::Core Qt6::DBus)
target_include_directories(gxde-ai-controller PRIVATE src)
install(TARGETS gxde-ai-controller RUNTIME DESTINATION bin)

add_executable(gxde-ai-see-controllertest tests/controllertest.cpp)
target_include_directories(gxde-ai-see-controllertest PRIVATE src)
target_link_libraries(gxde-ai-see-controllertest PRIVATE Qt6::Core)
install(FILES data/skills/gxde-os/SKILL.md DESTINATION share/gxde-ai-see/skills/gxde-os)

# Chat WebUI will use NodeJS + TypeScript + Vite + ReactJS...
find_program(NPM_EXECUTABLE npm REQUIRED)
set(WEBUI_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/web_ui)
set(WEBUI_OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/web_ui)
set(WEBUI_QRC ${CMAKE_CURRENT_BINARY_DIR}/web_ui.qrc)
set(WEBUI_RCC_CPP ${CMAKE_CURRENT_BINARY_DIR}/qrc_web_ui.cpp)
set(WEBUI_NPM_STAMP ${WEBUI_SOURCE_DIR}/node_modules/.package-lock.json)
file(GLOB_RECURSE WEBUI_INPUTS CONFIGURE_DEPENDS
    ${WEBUI_SOURCE_DIR}/src/*
    ${WEBUI_SOURCE_DIR}/scripts/*
    ${WEBUI_SOURCE_DIR}/public/*)
list(APPEND WEBUI_INPUTS
    ${WEBUI_SOURCE_DIR}/index.html
    ${WEBUI_SOURCE_DIR}/vite.config.ts
    ${WEBUI_SOURCE_DIR}/vite.compat.config.ts
    ${WEBUI_SOURCE_DIR}/vite.shared.ts
    ${WEBUI_SOURCE_DIR}/tsconfig.json
    ${WEBUI_SOURCE_DIR}/tsconfig.app.json
    ${WEBUI_SOURCE_DIR}/tsconfig.node.json)

add_custom_command(OUTPUT ${WEBUI_NPM_STAMP}
    COMMAND ${NPM_EXECUTABLE} ci --no-audit --no-fund
    WORKING_DIRECTORY ${WEBUI_SOURCE_DIR}
    DEPENDS ${WEBUI_SOURCE_DIR}/package.json ${WEBUI_SOURCE_DIR}/package-lock.json
    COMMENT "Installing web UI dependencies"
    VERBATIM)
add_custom_command(OUTPUT ${WEBUI_RCC_CPP}
    COMMAND ${NPM_EXECUTABLE} run build -- --outDir ${WEBUI_OUTPUT_DIR} --emptyOutDir
    COMMAND ${CMAKE_COMMAND} -DDIR=${WEBUI_OUTPUT_DIR} -DOUTPUT=${WEBUI_QRC}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/qrc_gen.cmake
    COMMAND Qt6::rcc --name web_ui --output ${WEBUI_RCC_CPP} ${WEBUI_QRC}
    WORKING_DIRECTORY ${WEBUI_SOURCE_DIR}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/translations/translation.conf
            ${WEBUI_NPM_STAMP} ${WEBUI_INPUTS}
            ${CMAKE_CURRENT_SOURCE_DIR}/cmake/qrc_gen.cmake
    COMMENT "Building web UI"
    VERBATIM)
target_sources(gxde-ai-see PRIVATE ${WEBUI_RCC_CPP})

# The portal panel is Qt Quick, styled by GXTK7 (QtQuick.Controls.Gxde).
qt_policy(SET QTP0001 NEW)
set(GXDE_AI_SEE_QML_FILES
    src/qml/ChatMemoryPanel.qml
    src/qml/ChatSettingsWindow.qml
    src/qml/SkillSettings.qml
    src/qml/ChatSkillsPanel.qml
    src/qml/AccountEditor.qml
    src/qml/ChatMainWindow.qml
    src/qml/PortalPanel.qml
    src/qml/PortalZone.qml
    src/qml/StagingList.qml
    src/qml/ContentFactory.qml
    src/qml/DropButton.qml
    src/qml/WindowGrid.qml
)
foreach(file IN LISTS GXDE_AI_SEE_QML_FILES)
    get_filename_component(alias "${file}" NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS "${alias}")
endforeach()
qt_add_qml_module(gxde-ai-see
    URI GxdeAiSee
    VERSION 1.0
    QML_FILES ${GXDE_AI_SEE_QML_FILES}
    NO_PLUGIN
)

# Taskbar style window access for the portal on X11 / treeland / wlroots.
if (XCB_FOUND)
    target_sources(gxde-ai-see PRIVATE src/portal/x11taskwindows.cpp)
    target_include_directories(gxde-ai-see PRIVATE ${XCB_INCLUDE_DIRS})
    target_link_libraries(gxde-ai-see PRIVATE ${XCB_LIBRARIES})
    target_compile_definitions(gxde-ai-see PRIVATE GXDE_HAVE_XCB=1)

    if (XCB_XFIXES_FOUND)
        target_include_directories(gxde-ai-see PRIVATE ${XCB_XFIXES_INCLUDE_DIRS})
        target_link_libraries(gxde-ai-see PRIVATE ${XCB_XFIXES_LIBRARIES})
        target_compile_definitions(gxde-ai-see PRIVATE GXDE_HAVE_XCB_XFIXES=1)
    endif ()
endif ()
if (TARGET Qt6::WaylandClient AND COMMAND qt6_generate_wayland_protocol_client_sources)
    target_sources(gxde-ai-see PRIVATE src/portal/wlrtaskwindows.cpp)
    qt6_generate_wayland_protocol_client_sources(gxde-ai-see
        PRIVATE_CODE
        FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/portal/protocols/wlr-foreign-toplevel-management-unstable-v1.xml
              ${CMAKE_CURRENT_SOURCE_DIR}/src/portal/protocols/relative-pointer-unstable-v1.xml
              ${CMAKE_CURRENT_SOURCE_DIR}/src/portal/protocols/treeland-dde-shell-v1.xml
              ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/protocols/ukui-shell.xml)
    # ukuiwindow.cpp obtains the native wl_surface through a QtGui QPA header.
    # Older Qt versions export GuiPrivate from Gui, newer ones package it separately.
    if (NOT TARGET Qt6::GuiPrivate)
        find_package(Qt6GuiPrivate REQUIRED)
    endif ()
    target_link_libraries(gxde-ai-see PRIVATE Qt6::WaylandClient Qt6::GuiPrivate)
    target_compile_definitions(gxde-ai-see PRIVATE GXDE_HAVE_WAYLAND_CLIENT=1)
endif ()

target_include_directories(gxde-ai-see PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    # the generated QML type registration includes headers by file name only
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/portal
    ${CMAKE_CURRENT_SOURCE_DIR}/src/staging
    ${DTK2WIDGET_INCLUDE_DIRS}
    ${DTK6GUI_INCLUDE_DIRS}
    ${ICU_INCLUDE_DIRS}
)

target_link_libraries(gxde-ai-see PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
    Qt6::Svg
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::WebEngineQuick
    Qt6::WebChannel
    GxdeBernese::Qt6
    ${DTK2WIDGET_LIBRARIES}
    ${DTK6GUI_LIBRARIES}
    ${ICU_LIBRARIES}
)

target_link_directories(gxde-ai-see PRIVATE
    ${DTK2WIDGET_LIBRARY_DIRS}
    ${DTK6GUI_LIBRARY_DIRS}
)

if (LayerShellQt_FOUND)
    target_link_libraries(gxde-ai-see PRIVATE LayerShellQt::Interface)
    target_compile_definitions(gxde-ai-see PRIVATE GXDE_HAVE_LAYERSHELLQT=1)
endif ()

add_executable(gxde-ai-see-selftest
    tests/selftest.cpp
    src/chat/chattheme.cpp
    src/factory/linktools.cpp
    src/factory/contentclassifier.cpp
    src/factory/factoryactions.cpp
    src/actions/texttools.cpp
)
target_include_directories(gxde-ai-see-selftest PRIVATE src ${ICU_INCLUDE_DIRS})
target_link_libraries(gxde-ai-see-selftest PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets ${ICU_LIBRARIES})

add_executable(gxde-ai-see-aicoretest
    tests/aicoretest.cpp
    src/chat/aicore.cpp
    src/chat/chatclient.cpp
    src/chat/memorycontext.cpp
    src/chat/chatattachments.cpp
    src/chat/chattitler.cpp
    src/config.cpp
)

target_include_directories(gxde-ai-see-aicoretest PRIVATE src src/chat)
target_link_libraries(gxde-ai-see-aicoretest PRIVATE Qt6::Core)
target_compile_definitions(gxde-ai-see-aicoretest PRIVATE
    TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")

add_executable(gxde-ai-see-attachmenttest
    tests/attachments.cpp
    src/chat/chatattachments.cpp
)
target_include_directories(gxde-ai-see-attachmenttest PRIVATE src)
target_link_libraries(gxde-ai-see-attachmenttest PRIVATE Qt6::Core Qt6::Gui)

add_executable(gxde-ai-see-themetest
    tests/themetest.cpp
    src/chat/chattheme.cpp
)
target_include_directories(gxde-ai-see-themetest PRIVATE src)
target_link_libraries(gxde-ai-see-themetest PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

install(TARGETS gxde-ai-see RUNTIME DESTINATION bin)
install(FILES data/gxde-ai-see.desktop data/gxde-ai-see-todo.desktop
        data/gxde-ai-see-portal.desktop DESTINATION share/applications)
install(DIRECTORY data/icons/hicolor/ DESTINATION share/icons/hicolor)
# 后台保活服务：gxde-k9 登录后按 .slimy 拉起 `gxde-ai-see --daemon`，
# 只有用户退出应用或取消「开机自启与后台保活」时才会停。
install(FILES data/gxde-k9/slimy/gxde-ai-see.slimy DESTINATION share/gxde-k9/slimy)

include(GNUInstallDirs)

# Ship the Skill and a native client together, on every supported architecture.
# The source example stays independently buildable outside the package.
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
find_program(WAYLAND_SCANNER_EXECUTABLE wayland-scanner REQUIRED)
set(AI_INPUT_SKILL "${CMAKE_CURRENT_SOURCE_DIR}/skills/gxde-wayland-computer-control")
set(AI_INPUT_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/ai-input/generated")
file(MAKE_DIRECTORY "${AI_INPUT_GENERATED}")
add_custom_command(
    OUTPUT "${AI_INPUT_GENERATED}/gxde_ai_input_client.h"
           "${AI_INPUT_GENERATED}/protocol.c"
    COMMAND "${WAYLAND_SCANNER_EXECUTABLE}" client-header
        "${AI_INPUT_SKILL}/references/gxde-ai-input-use-v1.xml"
        "${AI_INPUT_GENERATED}/gxde_ai_input_client.h"
    COMMAND "${WAYLAND_SCANNER_EXECUTABLE}" private-code
        "${AI_INPUT_SKILL}/references/gxde-ai-input-use-v1.xml"
        "${AI_INPUT_GENERATED}/protocol.c"
    DEPENDS "${AI_INPUT_SKILL}/references/gxde-ai-input-use-v1.xml"
    VERBATIM)
add_executable(gxde-ai-see-wayland-input
    "${AI_INPUT_SKILL}/scripts/input_client.cc"
    "${AI_INPUT_GENERATED}/gxde_ai_input_client.h"
    "${AI_INPUT_GENERATED}/protocol.c")
set_target_properties(gxde-ai-see-wayland-input PROPERTIES
    OUTPUT_NAME input_client CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF AUTORCC OFF)
target_include_directories(gxde-ai-see-wayland-input PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ai-input")
target_link_libraries(gxde-ai-see-wayland-input PRIVATE PkgConfig::WAYLAND_CLIENT)
install(DIRECTORY "${AI_INPUT_SKILL}"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/gxde-ai-see/skills"
    USE_SOURCE_PERMISSIONS COMPONENT Skills)
install(TARGETS gxde-ai-see-wayland-input
    RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/gxde-ai-see"
    COMPONENT Skills)

# Exercise real ACP sessions through the native bridge without starting a WebView.
add_executable(gxde-ai-see-paralleltest
    tests/parallelchat.cpp
    src/chat/chatbridge.cpp
    src/chat/chatclient.cpp
    src/chat/memorycontext.cpp
    src/chat/chatattachments.cpp
    src/chat/chattitler.cpp
    src/chat/aicore.cpp
    src/config.cpp
    src/translation_loader/translation_loader.cc
)
target_include_directories(gxde-ai-see-paralleltest PRIVATE src src/chat)
target_link_libraries(gxde-ai-see-paralleltest PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::WebEngineQuick)
target_compile_definitions(gxde-ai-see-paralleltest PRIVATE TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")

# Verify persistent file rewind through the native bridge and a real Core process.
add_executable(gxde-ai-see-rewindtest
    tests/rewindchat.cpp
    src/chat/chatbridge.cpp
    src/chat/chatclient.cpp
    src/chat/memorycontext.cpp
    src/chat/chatattachments.cpp
    src/chat/chattitler.cpp
    src/chat/aicore.cpp
    src/config.cpp
    src/translation_loader/translation_loader.cc
)
target_include_directories(gxde-ai-see-rewindtest PRIVATE src src/chat)
target_link_libraries(gxde-ai-see-rewindtest PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::WebEngineQuick)
target_compile_definitions(gxde-ai-see-rewindtest PRIVATE TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")

# Memory always builds from the original Java implementation in the same package.
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
unset(GXDE_BUILD_MEMORY CACHE)
unset(GXDE_MEMORY_EXECUTABLE CACHE)
set(GXDE_MEMORY_BUILD_MODE "auto" CACHE STRING "Java packaging mode: auto, native, runtime")
set_property(CACHE GXDE_MEMORY_BUILD_MODE PROPERTY STRINGS auto native runtime)
set(MEMORY_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
if(CMAKE_SIZEOF_VOID_P EQUAL 4 AND MEMORY_ARCH MATCHES "x86_64|amd64|i.86")
    set(MEMORY_ARCH "i386")
endif()
set(MEMORY_IMAGE "${CMAKE_CURRENT_BINARY_DIR}/memory-image")
set(MEMORY_STAMP "${CMAKE_CURRENT_BINARY_DIR}/memory-package.stamp")
file(GLOB_RECURSE MEMORY_INPUTS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/bin/memory_management/src/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/bin/memory_management/launcher/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/bin/memory_management/licenses/*")
add_custom_command(OUTPUT "${MEMORY_STAMP}"
    BYPRODUCTS "${MEMORY_IMAGE}/bin/gxde-ai-mem-mgr" "${CMAKE_CURRENT_BINARY_DIR}/gxde-ai-mem-mgr"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build-memory.py"
        --output "${MEMORY_IMAGE}" --arch "${MEMORY_ARCH}" --mode "${GXDE_MEMORY_BUILD_MODE}"
        --cc "${CMAKE_C_COMPILER}" "--cc-flags=${CMAKE_C_FLAGS}"
    DEPENDS ${MEMORY_INPUTS} bin/memory_management/build.gradle bin/memory_management/settings.gradle
        bin/memory_management/gradle.properties bin/memory_management/gradlew
        bin/memory_management/gradle/wrapper/gradle-wrapper.jar
        bin/memory_management/gradle/wrapper/gradle-wrapper.properties
        bin/memory_management/THIRD_PARTY.md scripts/build-memory.py tests/memory/native.py tests/memory/package.py
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building and testing the required Java memory package"
    VERBATIM)
add_custom_target(gxde-memory ALL DEPENDS "${MEMORY_STAMP}")
add_executable(gxde-ai-see-memorymanagertest tests/memorymanager.cpp src/chat/memorymanager.cpp src/chat/memorycontext.cpp)
target_include_directories(gxde-ai-see-memorymanagertest PRIVATE src)
target_link_libraries(gxde-ai-see-memorymanagertest PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::Qml)
target_compile_definitions(gxde-ai-see-memorymanagertest PRIVATE TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
add_dependencies(gxde-ai-see-memorymanagertest gxde-memory)
add_dependencies(gxde-ai-see gxde-memory)
enable_testing()
add_test(NAME controller COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/controller" "$<TARGET_FILE:gxde-ai-controller>")
add_test(NAME controller-wallpaper COMMAND gxde-ai-see-controllertest)
add_test(NAME memory-manager COMMAND gxde-ai-see-memorymanagertest)
add_test(NAME memory-native COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/memory/native.py" "${MEMORY_IMAGE}/bin/gxde-ai-mem-mgr")
add_test(NAME memory-package COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/memory/package.py" "${MEMORY_IMAGE}")
install(DIRECTORY "${MEMORY_IMAGE}/" DESTINATION lib/gxde-ai-see/memory USE_SOURCE_PERMISSIONS)
install(DIRECTORY "${MEMORY_IMAGE}/notices/" DESTINATION share/doc/gxde-ai-see/memory)
install(CODE [[
    file(MAKE_DIRECTORY "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin")
    file(REMOVE "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin/gxde-ai-mem-mgr")
    file(CREATE_LINK "../lib/gxde-ai-see/memory/bin/gxde-ai-mem-mgr"
        "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin/gxde-ai-mem-mgr" SYMBOLIC)
]])

add_executable(gxde-ai-see-memorytest
    tests/memorychat.cpp
    src/chat/chatclient.cpp
    src/chat/memorycontext.cpp
    src/chat/chatattachments.cpp
    src/chat/aicore.cpp
    src/config.cpp)
target_include_directories(gxde-ai-see-memorytest PRIVATE src src/chat)
target_link_libraries(gxde-ai-see-memorytest PRIVATE Qt6::Core)
target_compile_definitions(gxde-ai-see-memorytest PRIVATE TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")

add_dependencies(gxde-ai-see-memorytest gxde-memory)

add_executable(gxde-ai-see-skilltest tests/skills.cpp src/chat/aicore.cpp)
target_include_directories(gxde-ai-see-skilltest PRIVATE src)
target_link_libraries(gxde-ai-see-skilltest PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::Qml)
target_compile_definitions(gxde-ai-see-skilltest PRIVATE TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")

add_executable(gxde-ai-see-bundledskilltest tests/bundledskills.cpp src/chat/aicore.cpp)
target_include_directories(gxde-ai-see-bundledskilltest PRIVATE src)
target_link_libraries(gxde-ai-see-bundledskilltest PRIVATE Qt6::Core)

add_test(NAME wayland-skill-package COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/wayland/package.py" "${CMAKE_CURRENT_BINARY_DIR}")
