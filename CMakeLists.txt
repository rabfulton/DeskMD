cmake_minimum_required(VERSION 3.21)
project(deskmd VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)

include(GNUInstallDirs)

add_library(deskmd_core STATIC
    src/code_highlight.c
    src/highlighter.cpp
    src/imagehelper.cpp
    src/keybindings.cpp
    src/mermaidhelper.cpp
    src/notedocument.cpp
    src/noteeditor.cpp
    src/notestore.cpp
    src/settings.cpp
    src/singleinstance.cpp
)
target_include_directories(deskmd_core PUBLIC src)
target_link_libraries(deskmd_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)
target_compile_options(deskmd_core PRIVATE -Wall -Wextra -Wpedantic)

set(DESKMD_QML_FILES
    qml/Main.qml
    qml/Theme.qml
    qml/DesktopFlickable.qml
    qml/IconButton.qml
    qml/EditorMenu.qml
    qml/FindBar.qml
    qml/Sidebar.qml
    qml/SidebarMenus.qml
    qml/EditorPane.qml
    qml/SettingsDialog.qml
    qml/RenameDialog.qml
    qml/ConfirmDialog.qml
    qml/FileDialogs.qml
)
foreach(qml_file IN LISTS DESKMD_QML_FILES)
    get_filename_component(qml_name "${qml_file}" NAME)
    set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${qml_name}")
endforeach()

qt_add_qml_module(deskmd_qml
    URI qml
    VERSION 1.0
    STATIC
    NO_PLUGIN
    RESOURCE_PREFIX /
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml"
    QML_FILES ${DESKMD_QML_FILES}
)
target_link_libraries(deskmd_qml PRIVATE Qt6::Qml Qt6::Quick)

add_executable(deskmd
    src/main.cpp
    resources.qrc
)
target_compile_definitions(deskmd PRIVATE DESKMD_VERSION="${PROJECT_VERSION}")
target_link_libraries(deskmd PRIVATE deskmd_core deskmd_qml)

install(TARGETS deskmd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES assets/deskmd.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/deskmd.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

option(BUILD_TESTING "Build developer tests" OFF)
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    add_executable(deskmd_tests tests/backend_test.cpp resources.qrc)
    target_compile_definitions(deskmd_tests PRIVATE DESKMD_VERSION="${PROJECT_VERSION}")
    target_link_libraries(deskmd_tests PRIVATE deskmd_core deskmd_qml Qt6::Test)
    add_test(NAME backend COMMAND deskmd_tests)
    set_tests_properties(backend PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=")
endif()
