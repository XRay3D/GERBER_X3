#[[
 Author    :  Damir Bakiev
 Version   :  na
 Date      :  ХХ ХХХ 2026
 Website   :  na
 Copyright :  Damir Bakiev 2016-2026
 License   :
 Use, modification & distribution is subject to Boost Software License Ver 1.
 http://www.boost.org/LICENSE_1_0.txt
]]
cmake_minimum_required(VERSION 4.0)

project(file_step LANGUAGES CXX)

# Без Open CASCADE модуля просто нет, остальное собирается как обычно.
# Версия сравнивается здесь: сам пакет принимает лишь точное совпадение. В 8.0
# библиотеки поделены иначе.
find_package(OpenCASCADE CONFIG QUIET)
if(NOT OpenCASCADE_FOUND OR OpenCASCADE_VERSION VERSION_LESS 7.9 OR OpenCASCADE_VERSION VERSION_GREATER_EQUAL 8.0)
  message(STATUS "Open CASCADE 7.9 is not found: STEP files will not be supported")
  return()
endif()

set(PLUG_NAME "STEP")
set(PLUG_INFO "Opening STEP Files")
set(PLUG_AUTHOR "X-Ray aka Bakiev Damir")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../../description.json.in
               ${CMAKE_CURRENT_BINARY_DIR}/description.json NEWLINE_STYLE UNIX)

# Читатель отдельно: заголовки и определения Open CASCADE с кодом программы не
# смешиваются.
add_library(step_reader STATIC step_reader.cpp step_reader.h)
set_target_properties(step_reader PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF UNITY_BUILD OFF)
target_include_directories(step_reader SYSTEM PRIVATE ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(step_reader
    PRIVATE TKDESTEP TKXSBase TKMesh TKTopAlgo TKBRep TKG3d TKGeomBase TKMath TKernel)
# Собранной статически (packaging/occt) в Windows нужно знать, что импорта из DLL нет.
get_target_property(OCCT_LIBRARY_TYPE TKernel TYPE)
if(OCCT_LIBRARY_TYPE STREQUAL "STATIC_LIBRARY")
  target_compile_definitions(step_reader PRIVATE OCCT_STATIC_BUILD)
endif()

file(GLOB HEADERS CONFIGURE_DEPENDS *.h)
file(GLOB SOURCES CONFIGURE_DEPENDS *.cpp)
list(FILTER SOURCES EXCLUDE REGEX "step_reader\\.cpp$")

add_library(${PROJECT_NAME} SHARED ${HEADERS} ${SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/description.json)

target_enable_pch(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME}
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Widgets file_model3d step_reader)

target_link_ggcore(${PROJECT_NAME})

target_setup_translations(${PROJECT_NAME} ${HEADERS} ${SOURCES})

# Справка модуля -- doc/ (ресурсы :/help/file_step/).
help_add_module(${PROJECT_NAME})
