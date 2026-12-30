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

project(common LANGUAGES CXX)

find_package(
  Qt6
  COMPONENTS Qml
  REQUIRED)
find_package(ICU REQUIRED COMPONENTS uc i18n)

file(GLOB HEADERS CONFIGURE_DEPENDS *.h)
file(GLOB SOURCES CONFIGURE_DEPENDS *.cpp)

add_library(${PROJECT_NAME} STATIC ${HEADERS} ${SOURCES})

target_enable_pch(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(
  ${PROJECT_NAME}
  PUBLIC ICU::i18n
         ICU::uc
         apphelp
         filetree
         gi
         shape
         simdjson
         $<$<PLATFORM_ID:Linux>:tbb>
         tooldatabase
         Qt6::Qml
         Qt6::Widgets)

# Отладчик скриптов: внутренние заголовки Qt Qml нужны ему одному, поэтому его
# файл собирается отдельно, без PCH и UNITY. Нет их -- программа без отладчика.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 QUIET OPTIONAL_COMPONENTS QmlPrivate)
set_source_files_properties(jsdebugger.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON SKIP_PRECOMPILE_HEADERS ON)
if(TARGET Qt6::QmlPrivate)
  set_source_files_properties(jsdebugger.cpp PROPERTIES COMPILE_DEFINITIONS GG_JS_DEBUGGER)
  target_link_libraries(${PROJECT_NAME} PRIVATE $<BUILD_INTERFACE:Qt6::QmlPrivate>)
else()
  message(STATUS "Нет Qt6::QmlPrivate -- скрипты без отладчика")
endif()

target_setup_translations(${PROJECT_NAME} ${HEADERS} ${SOURCES})

# add_subdirectory(doublespinbox)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
