cmake_minimum_required(VERSION 3.22)

project(GoldenDictPP VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Qt 6 SDK location: pass -DCMAKE_PREFIX_PATH=<qt>/6.9.3/msvc2022_64
find_package(Qt6 6.6 REQUIRED COMPONENTS Quick QuickControls2 QuickLayouts QuickEffects
                                     Widgets WebEngineQuick)

qt_standard_project_setup()

# Align the generated qmldir's `prefer :/qt/qml/Aqua/` with the QTP0001
# resource layout so the exe works standalone (no sibling Aqua/ folder on disk).
qt_policy(SET QTP0001 NEW)

qt_add_executable(goldendictpp WIN32
    src/main.cpp
    src/bridge/aquatheme.h         src/bridge/aquatheme.cpp
    src/bridge/aquaapp.h           src/bridge/aquaapp.cpp
    src/bridge/lookupcontroller.h  src/bridge/lookupcontroller.cpp
    src/bridge/historycontroller.h src/bridge/historycontroller.cpp
    src/bridge/favoritescontroller.h src/bridge/favoritescontroller.cpp
        src/core/dictlibrary.h         src/core/dictlibrary.cpp
    src/dict/dictsource.h          src/dict/formatregistry.h     src/dict/formatregistry.cpp
    src/dict/textutil.h            src/dict/textutil.cpp
    src/dict/stardict/stardict.h   src/dict/stardict/stardict.cpp
    src/dict/mdict/mdict.h         src/dict/mdict/mdict.cpp
    src/dict/dsl/dsl.h             src/dict/dsl/dsl.cpp
    src/dict/xdxf/xdxf.h           src/dict/xdxf/xdxf.cpp
    src/dict/dictd/dictd.h         src/dict/dictd/dictd.cpp
    src/core/articlehtml.h         src/core/articlehtml.cpp
)

target_include_directories(goldendictpp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

qt_add_qml_module(goldendictpp
    URI Aqua
    VERSION 1.0
    IMPORTS QtWebEngine
    QML_FILES
        src/qml/Main.qml
        src/qml/ArticleWeb.qml
        src/qml/AquaIcon.qml
        src/qml/AquaIconButton.qml
        src/qml/AquaSegmented.qml
        src/qml/CapsuleSearchField.qml
        src/qml/DictChip.qml
        src/qml/DictChipBar.qml
        src/qml/GlassBar.qml
        src/qml/SidebarView.qml
        src/qml/SettingsWindow.qml
        src/qml/ScanPopup.qml
)

target_compile_definitions(goldendictpp PRIVATE GDPP_WITH_WEBENGINE)

target_link_libraries(goldendictpp PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickLayouts
    Qt6::QuickEffects
    Qt6::Widgets
    Qt6::WebEngineQuick
    Qt6::WebEngineCore
)

if(WIN32)
    target_compile_definitions(goldendictpp PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(goldendictpp PRIVATE dwmapi)
endif()

# =====================================================================
# Runtime deployment
#   * GDPP_DEPLOY_RUNTIME=ON  -> windeployqt runs after every build, so
#     build/<cfg>/goldendictpp.exe runs without Qt on PATH (first run copies
#     ~300 MB incl. QtWebEngine resources; later runs are incremental).
#   * `cmake --install build/msvc --prefix dist` additionally produces a
#     fully self-contained dist/ folder via qt_generate_deploy_qml_app_script.
# =====================================================================
option(GDPP_DEPLOY_RUNTIME "Copy the Qt runtime next to the executable after build" ON)

if(WIN32 AND GDPP_DEPLOY_RUNTIME)
    get_target_property(_qmake_location Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_location}" DIRECTORY)
    find_program(WINDEPLOYQT_EXE
        NAMES windeployqt
        HINTS "${_qt_bin_dir}"
        REQUIRED)

    add_custom_command(TARGET goldendictpp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E echo
                "-- deploying Qt runtime next to $<TARGET_FILE_NAME:goldendictpp>"
        COMMAND "${WINDEPLOYQT_EXE}"
                --dir "$<TARGET_FILE_DIR:goldendictpp>"
                --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/src/qml"
                --no-compiler-runtime
                --verbose 0
                "$<TARGET_FILE:goldendictpp>"
        VERBATIM
        COMMENT "windeployqt -> $<TARGET_FILE_DIR:goldendictpp>")
endif()

# Self-contained install tree: `cmake --install build/msvc --prefix dist`
# Layout: dist/bin holds the exe + all Qt runtime, matching the deploy script.
include(GNUInstallDirs)
install(TARGETS goldendictpp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

qt_generate_deploy_qml_app_script(
    TARGET goldendictpp
    OUTPUT_SCRIPT _aqua_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${_aqua_deploy_script})
