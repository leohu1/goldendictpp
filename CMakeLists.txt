cmake_minimum_required(VERSION 3.22)

project(GoldenDictPP VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Qt 6 SDK location: pass -DCMAKE_PREFIX_PATH=<qt>/6.9.3/msvc2022_64
find_package(Qt6 6.6 REQUIRED COMPONENTS Quick QuickControls2 QuickLayouts QuickEffects
                                     Widgets WebEngineQuick WebEngineCore WebEngineWidgets
                                     Network Concurrent Xml Svg Multimedia Core5Compat)

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# Toolchain sanity check: this project is built against the MSVC Qt package
# (msvc2022_64). CLion's bundled MinGW toolchain produces a wall of unrelated
# errors, so fail at configure time with an actionable message instead.
# ---------------------------------------------------------------------------
if(WIN32 AND NOT MSVC)
    get_target_property(_aqua_qt_core_implib Qt6::Core IMPORTED_IMPLIB)
    if(_aqua_qt_core_implib AND _aqua_qt_core_implib MATCHES "msvc")
        message(FATAL_ERROR
            "当前使用的是非 MSVC 编译器（${CMAKE_CXX_COMPILER_ID}），但 Qt 是 MSVC 版："
            "${_aqua_qt_core_implib}\n"
            "请在 CLion 中把 Toolchain 切换为 Visual Studio（或从 "
            "x64 Native Tools Command Prompt 构建），不要使用 CLion 自带的 MinGW。")
    endif()
endif()

get_target_property(_aqua_qmake Qt6::qmake IMPORTED_LOCATION)
get_filename_component(_aqua_qt_bin "${_aqua_qmake}" DIRECTORY)
find_program(AQUA_LRELEASE_EXE NAMES lrelease HINTS "${_aqua_qt_bin}")

# Align the generated qmldir's `prefer :/qt/qml/Aqua/` with the QTP0001
# resource layout so the exe works standalone (no sibling Aqua/ folder on disk).
qt_policy(SET QTP0001 NEW)
# QML_FILES live in a src/qml/ subdirectory; NEW asks Qt to generate the extra
# qmldir files instead of emitting the QTP0004 author warning at configure time.
qt_policy(SET QTP0004 NEW)

qt_add_executable(goldendictpp WIN32
    src/main.cpp
    src/bridge/aquatheme.h         src/bridge/aquatheme.cpp
    src/bridge/aquaapp.h           src/bridge/aquaapp.cpp
    src/bridge/chipdraghelper.cpp
    src/bridge/lookupcontroller.h  src/bridge/lookupcontroller.cpp
    src/bridge/historycontroller.h src/bridge/historycontroller.cpp
    src/bridge/favoritescontroller.h src/bridge/favoritescontroller.cpp
        src/core/dictlibrary.h         src/core/dictlibrary.cpp
    src/core/textnormalize.cpp
    src/dict/dictsource.h          src/dict/formatregistry.h     src/dict/formatregistry.cpp
    src/dict/textutil.h            src/dict/textutil.cpp
    src/dict/stardict/stardict.h   src/dict/stardict/stardict.cpp
    src/dict/mdict/mdict.h         src/dict/mdict/mdict.cpp
    src/dict/dsl/dsl.h             src/dict/dsl/dsl.cpp
    src/dict/xdxf/xdxf.h           src/dict/xdxf/xdxf.cpp
    src/dict/dictd/dictd.h         src/dict/dictd/dictd.cpp
    src/core/articlehtml.h         src/core/articlehtml.cpp
    src/semantic/semanticsearch.h  src/semantic/semanticsearch.cpp
    src/core/linkutils.h           src/core/linkutils.cpp
)

set_source_files_properties(src/qml/Metrics.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

target_include_directories(goldendictpp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

qt_add_qml_module(goldendictpp
    URI Aqua
    VERSION 1.0
    IMPORTS QtWebEngine
    QML_FILES
        src/qml/Main.qml
        src/qml/ArticleWeb.qml
        src/qml/Metrics.qml
        src/qml/AquaButton.qml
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

target_compile_definitions(goldendictpp PRIVATE GDPP_WITH_WEBENGINE
                                          GDPP_VERSION="${PROJECT_VERSION}")

# =====================================================================
# Translations: compile the checked-in .ts into a .qm and ship it next to
# the executable. Refresh the .ts after changing strings with
#   pwsh -File scripts/update-translations.ps1
# =====================================================================
set(AQUA_TS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/translations/aqua_en_US.ts")
set(AQUA_QM_FILE "${CMAKE_CURRENT_BINARY_DIR}/translations/aqua_en_US.qm")
if(EXISTS "${AQUA_TS_FILE}" AND AQUA_LRELEASE_EXE)
    add_custom_command(
        OUTPUT "${AQUA_QM_FILE}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/translations"
        COMMAND "${AQUA_LRELEASE_EXE}" -silent "${AQUA_TS_FILE}" -qm "${AQUA_QM_FILE}"
        DEPENDS "${AQUA_TS_FILE}"
        COMMENT "lrelease -> ${AQUA_QM_FILE}")
    add_custom_target(aqua_translations ALL DEPENDS "${AQUA_QM_FILE}")
    add_dependencies(goldendictpp aqua_translations)
    add_custom_command(TARGET goldendictpp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "$<TARGET_FILE_DIR:goldendictpp>/translations"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${AQUA_QM_FILE}"
                "$<TARGET_FILE_DIR:goldendictpp>/translations/aqua_en_US.qm"
        COMMENT "deploying translations")
    install(FILES "${AQUA_QM_FILE}"
            DESTINATION "${CMAKE_INSTALL_BINDIR}/translations")
endif()

target_link_libraries(goldendictpp PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickLayouts
    Qt6::QuickEffects
    Qt6::Widgets
    Qt6::WebEngineQuick
    Qt6::WebEngineCore
    Qt6::WebEngineWidgets
    # Used by the shell itself (audio playback, background FTS/probe threads,
    # codec fallbacks for the built-in parsers), independent of gdcore.
    Qt6::Network
    Qt6::Concurrent
    Qt6::Xml
    Qt6::Svg
    Qt6::Multimedia
    Qt6::Core5Compat
)

if(WIN32)
    target_compile_definitions(goldendictpp PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(goldendictpp PRIVATE dwmapi)
endif()

# =====================================================================
# Dictionary-layer smoke test (no GUI): aqua_dict_test <dict> <word>...
# =====================================================================
option(GDPP_BUILD_TESTS "Build the unit/smoke test executables" ON)

# vcpkg export location (used by the engine block below and by the tests).
set(AQUA_VCPKG_EXPORT
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/_deps/vcpkg-export/goldendict-ng-vcpkg-export")

if(GDPP_BUILD_TESTS)
    enable_testing()
    add_executable(aqua_dict_test
        tests/dicts/dict_test.cpp
        src/dict/formatregistry.cpp
        src/dict/textutil.cpp
        src/dict/stardict/stardict.cpp
        src/dict/mdict/mdict.cpp
        src/dict/dsl/dsl.cpp
        src/dict/xdxf/xdxf.cpp
        src/dict/dictd/dictd.cpp)
    target_include_directories(aqua_dict_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(aqua_dict_test PRIVATE Qt6::Core)
    if(WIN32)
        target_compile_definitions(aqua_dict_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()

    # Query-normalization unit tests (no dictionaries required).
    add_executable(aqua_normalize_test
        tests/core/normalize_test.cpp
        src/core/textnormalize.cpp)
    target_include_directories(aqua_normalize_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(aqua_normalize_test PRIVATE Qt6::Core)
    if(EXISTS "${AQUA_VCPKG_EXPORT}/installed/x64-windows/lib/opencc.lib")
        target_include_directories(aqua_normalize_test PRIVATE
            "${AQUA_VCPKG_EXPORT}/installed/x64-windows/include")
        target_link_libraries(aqua_normalize_test PRIVATE
            "${AQUA_VCPKG_EXPORT}/installed/x64-windows/lib/opencc.lib")
        add_custom_command(TARGET aqua_normalize_test POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${AQUA_VCPKG_EXPORT}/installed/x64-windows/bin/opencc.dll"
                    "$<TARGET_FILE_DIR:aqua_normalize_test>"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                    "${AQUA_VCPKG_EXPORT}/installed/x64-windows/share/opencc"
                    "$<TARGET_FILE_DIR:aqua_normalize_test>/opencc")
    endif()
    if(WIN32)
        target_compile_definitions(aqua_normalize_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()

    add_test(NAME normalize COMMAND aqua_normalize_test)
    # With GDPP_DEPLOY_RUNTIME=OFF the Qt DLLs stay in the SDK, so point the test
    # at the Qt bin directory instead of requiring windeployqt.
    set_tests_properties(normalize PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${_aqua_qt_bin}")
    # Headless startup smoke: launches the real application with an isolated
    # settings file and AQUA_DIAG, asserting that the library diagnostic line is
    # printed (this exercises exe startup + dictionary library without a UI).
    add_test(NAME startup_smoke COMMAND goldendictpp)
    set_tests_properties(startup_smoke PROPERTIES
        ENVIRONMENT "AQUA_DIAG=1;AQUA_SETTINGS=${CMAKE_CURRENT_BINARY_DIR}/startup-smoke.ini"
        PASS_REGULAR_EXPRESSION "DIAG dicts=[0-9]+"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${_aqua_qt_bin}")

    add_test(NAME dictionary_smoke COMMAND aqua_dict_test
             "${CMAKE_CURRENT_SOURCE_DIR}/tests/dicts" apple)
    set_tests_properties(dictionary_smoke PROPERTIES
        SKIP_RETURN_CODE 77
        DISABLED TRUE)
endif()

# =====================================================================
# Optional: goldendict-ng engine (gdcore.lib)
#   Build it first (docs/gdcore-plan.md):
#     cmake --build build-upstream --target gdcore
#   Then configure this project with -DGDPP_WITH_GDCCORE=ON. MDX/BGL/DSL/…
#   are then served by the upstream engine; the built-in parsers stay as
#   fallback when gdcore fails to load a file.
# =====================================================================
# Default to the upstream engine whenever its library has been built: the
# built-in MDict parser is still incomplete (wrong header/index parsing), so
# without gdcore most real dictionaries return no hits.
set(_gdcore_default OFF)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/build-upstream/gdcore.lib")
    set(_gdcore_default ON)
endif()
option(GDPP_WITH_GDCCORE "Use goldendict-ng engine (../build-upstream/gdcore.lib)" ${_gdcore_default})

if(GDPP_WITH_GDCCORE)
    set(GD_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/goldendict-ng")
    set(GD_BUILD "${CMAKE_CURRENT_SOURCE_DIR}/build-upstream")
    set(VCPKG_EXPORT
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/_deps/vcpkg-export/goldendict-ng-vcpkg-export")

    if(NOT EXISTS "${GD_BUILD}/gdcore.lib")
        message(FATAL_ERROR
            "gdcore.lib not found at ${GD_BUILD}/gdcore.lib.\n"
            "Build it first: cmake --build build-upstream --target gdcore")
    endif()
    if(NOT EXISTS "${VCPKG_EXPORT}/installed/x64-windows")
        message(FATAL_ERROR "vcpkg export missing: ${VCPKG_EXPORT}")
    endif()


    target_sources(goldendictpp PRIVATE
        src/dict/gdcore/gdcore_source.h
        src/dict/gdcore/gdcore_source.cpp
        src/dict/gdcore/bres_scheme_handler.h
        src/dict/gdcore/bres_scheme_handler.cpp)

    target_include_directories(goldendictpp PRIVATE
        "${GD_ROOT}/src"
        "${GD_ROOT}/src/common"
        "${GD_ROOT}/thirdparty"
        "${GD_ROOT}/src/dict"
        "${GD_ROOT}/src/dict/utils"
        "${GD_BUILD}/goldendict_autogen/include"
        "${AQUA_VCPKG_EXPORT}/installed/x64-windows/include")

    target_compile_definitions(goldendictpp PRIVATE GDPP_WITH_GDCCORE)

    file(GLOB VCPKG_LIBS "${VCPKG_EXPORT}/installed/x64-windows/lib/*.lib")

    target_link_libraries(goldendictpp PRIVATE
        "${GD_BUILD}/gdcore.lib"
        "${GD_BUILD}/thirdparty/eb/eb.lib"
        ${VCPKG_LIBS}
        Qt6::WebEngineCore Qt6::WebEngineWidgets)

    # Runtime DLLs used by the upstream engine (xapian, opencc, eb, …).
    add_custom_command(TARGET goldendictpp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${VCPKG_EXPORT}/installed/x64-windows/bin"
                "$<TARGET_FILE_DIR:goldendictpp>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${GD_BUILD}/goldendict/eb.dll"
                "$<TARGET_FILE_DIR:goldendictpp>"
        COMMENT "deploying gdcore runtime DLLs")

    # Install-time payload for the engine: without these DLLs a plain
    # `cmake --install` tree cannot launch (xapian/opencc/eb are runtime deps of
    # gdcore.lib and are not part of the Qt deploy script).
    install(DIRECTORY "${VCPKG_EXPORT}/installed/x64-windows/bin/"
            DESTINATION "${CMAKE_INSTALL_BINDIR}"
            FILES_MATCHING PATTERN "*.dll")
    install(FILES "${GD_BUILD}/goldendict/eb.dll"
            DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(DIRECTORY "${VCPKG_EXPORT}/installed/x64-windows/share/opencc/"
            DESTINATION "${CMAKE_INSTALL_BINDIR}/opencc")

    # OpenCC data files for Simplified <-> Traditional query variants.
    add_custom_command(TARGET goldendictpp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${AQUA_VCPKG_EXPORT}/installed/x64-windows/share/opencc"
                "$<TARGET_FILE_DIR:goldendictpp>/opencc"
        COMMENT "deploying OpenCC data")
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
                --skip-plugin-types position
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
    DEPLOY_TOOL_OPTIONS --skip-plugin-types position
)
install(SCRIPT ${_aqua_deploy_script})
