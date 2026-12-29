#[[
 Author    :  Damir Bakiev
 Version   :  na
 Date      :  December 29, 2026
 Website   :  na
 Copyright :  Damir Bakiev 2016-2026
 License   :
 Use, modification & distribution is subject to Boost Software License Ver 1.
 http://www.boost.org/LICENSE_1_0.txt
]]
cmake_minimum_required(VERSION 4.0)

project(gctoolpath LANGUAGES CXX)

set(PLUG_NAME "Scripted")
set(PLUG_INFO "Scripted")
set(PLUG_AUTHOR "X-Ray aka Bakiev Damir")

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../../description.json.in
               ${CMAKE_CURRENT_BINARY_DIR}/description.json NEWLINE_STYLE UNIX)

# Расчёт -- сценарий scripts/toolpaths/*.js над шагами ядра (gc_steps_js): своей
# геометрии у плагина нет.
add_library(gc_toolpath STATIC toolpath.cpp toolpath.h)
target_link_libraries(gc_toolpath PUBLIC ggcore)

file(GLOB HEADERS CONFIGURE_DEPENDS *.h)
file(GLOB SOURCES CONFIGURE_DEPENDS *.cpp)
file(GLOB JSONS CONFIGURE_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/*.json)

list(FILTER HEADERS EXCLUDE REGEX "/toolpath\\.h$")
list(FILTER SOURCES EXCLUDE REGEX "/toolpath\\.cpp$")

set(PROJECT_SOURCES ${HEADERS} ${JSONS} ${SOURCES})

add_library(${PROJECT_NAME} SHARED ${PROJECT_SOURCES})

target_enable_pch(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME}
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE gc_toolpath)

target_setup_translations(${PROJECT_NAME} ${HEADERS} ${SOURCES})

# Справка модуля -- doc/ (ресурсы :/help/gctoolpath/).
help_add_module(${PROJECT_NAME})
