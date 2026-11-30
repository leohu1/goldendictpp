# gdcore — goldendict-ng 词典 core 静态库（试验性，第二轮：core 全集）
# cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
#   -DCMAKE_TOOLCHAIN_FILE=<vcpkg-export>/scripts/buildsystems/vcpkg.cmake \
#   -DVCPKG_TARGET_TRIPLET=x64-windows -DVCPKG_MANIFEST_MODE=OFF \
#   -DCMAKE_PREFIX_PATH=<qt>/msvc2022_64
cmake_minimum_required(VERSION 3.22)
project(gdcore LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

set(GD_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../goldendict-ng")
set(GD_SRC "${GD_ROOT}/src")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Concurrent Xml Svg)
find_package(ZLIB REQUIRED)

file(GLOB CORE_CC ${GD_SRC}/*.cc)
file(GLOB DICT_CC ${GD_SRC}/dict/*.cc)
file(GLOB COMMON_CC ${GD_SRC}/common/*.cc)

# 排除：UI / 平台 / 需要 xapian 与 zim 等重依赖又暂不需要的模块
set(EXCLUDE
  delegate.cc mainwindow.cc article_maker.cc article_netmgr.cc
  program.cc groupcombobox.cc dictionarybar.cc dictgroupwidget.cc
  preferences.cc translatebox.cc scanpopup.cc about.cc ankiconnector.cc
  fulltextsearch.cc ftshelpers.cc zim.cc slob.cc epwing.cc epwing_book.cc
  epwing_charmap.cc dictserver.cc voiceengines.cc forvo.cc lingualibre.cc
  mediawiki.cc website.cc programs.cc hotspot.cc mouseover.cc
  trayicon.cc audiolink.cc loaddictionaries.cc hunspell.cc
  dictionary_icon_name.cc dictionary_group.cc wordlist.cc
)
foreach(f ${EXCLUDE})
  list(REMOVE_ITEM CORE_CC ${GD_SRC}/${f})
  list(REMOVE_ITEM DICT_CC ${GD_SRC}/dict/${f})
  list(REMOVE_ITEM COMMON_CC ${GD_SRC}/common/${f})
endforeach()

add_library(gdcore STATIC ${CORE_CC} ${DICT_CC} ${COMMON_CC})

target_include_directories(gdcore PUBLIC ${GD_SRC} ${GD_SRC}/common)
target_compile_definitions(gdcore PRIVATE
  MAKE_ZIM_SUPPORT=0 MAKE_CHINESE_CONVERSION_SUPPORT=0 NO_FFMPEG_PLAYER)

target_link_libraries(gdcore PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent Qt6::Xml Qt6::Svg ZLIB::ZLIB)
