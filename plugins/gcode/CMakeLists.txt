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

project(gcode)

find_package(
  Qt6
  COMPONENTS OpenGL OpenGLWidgets
  REQUIRED)

file(GLOB HEADERS CONFIGURE_DEPENDS *.h)
file(GLOB SOURCES CONFIGURE_DEPENDS *.cpp)
file(GLOB UIS CONFIGURE_DEPENDS *.ui)
file(GLOB JS_SCRIPTS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.js")
file(GLOB JS_POSTS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/posts/*.js"
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/posts/*.md")

file(GLOB JS_HOOKS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/hooks/*.md")
file(GLOB JS_HOOK_EXAMPLES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/hooks/examples/*.js")
file(GLOB JS_TOOLPATHS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/toolpaths/*.js"
     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/toolpaths/*.md")

qt_add_resources(QRC_SOURCES gc_scripts.qrc)

set(PROJECT_SOURCES ${HEADERS} ${SOURCES} ${UIS} ${QRC_SOURCES})

add_library(${PROJECT_NAME} STATIC ${PROJECT_SOURCES})

target_enable_pch(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})

# common и file_plugins -- явно: раньше их каталоги прилетали сюда через
# кольцо geometry -> common -> filetree -> file_plugins, а Geo это кольцо
# не замыкает (он линкует только Qt6::Gui).
target_link_libraries(
  ${PROJECT_NAME} PUBLIC geometry common file_plugins ctre Qt6::Qml
                         Qt6::OpenGL Qt6::OpenGLWidgets)

# Copy JS scripts to output directory so users can view and edit them
add_custom_target(
  ${PROJECT_NAME}_scripts ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory "${SCRIPTS_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${JS_SCRIPTS} "${SCRIPTS_DIR}/"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${SCRIPTS_DIR}/posts"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${JS_POSTS} "${SCRIPTS_DIR}/posts/"
  # Вставки: в саму папку -- только описание, примеры лежат уровнем ниже и не
  # действуют, пока их не скопируют наверх.
  COMMAND ${CMAKE_COMMAND} -E make_directory "${SCRIPTS_DIR}/hooks/examples"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${JS_HOOKS} "${SCRIPTS_DIR}/hooks/"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${JS_HOOK_EXAMPLES} "${SCRIPTS_DIR}/hooks/examples/"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${SCRIPTS_DIR}/toolpaths"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${JS_TOOLPATHS} "${SCRIPTS_DIR}/toolpaths/"
  DEPENDS ${JS_SCRIPTS} ${JS_POSTS} ${JS_HOOKS} ${JS_HOOK_EXAMPLES} ${JS_TOOLPATHS}
  COMMENT "Copying GCode scripts and posts to ${SCRIPTS_DIR}/")
add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_scripts)

target_setup_translations(${PROJECT_NAME} ${HEADERS} ${SOURCES} ${UIS})

# Ядро приезжает в .so-плагин динамически через ggcore; gc_<name>-прослойки
# (код самих плагинов) остаются статическими внутри своих .so.
foreach(SUBDIRECTORY ${GCODE_PLUGINS})
  add_subdirectory(${SUBDIRECTORY})
  target_link_ggcore(gc${SUBDIRECTORY})
endforeach()

# Справка модуля -- doc/ (ресурсы :/help/gcode/).
help_add_module(${PROJECT_NAME})

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
