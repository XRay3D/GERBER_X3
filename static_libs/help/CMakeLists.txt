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
# Окно справки: справка модулей из ресурсов, ссылки, поиск, F1 и «?».
# Только Qt -- от программы ничего не берёт; справку модулей подключает
# help_add_module() из cmake/HelpModule.cmake.
cmake_minimum_required(VERSION 4.0)

project(apphelp LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

include(${CMAKE_CURRENT_LIST_DIR}/cmake/HelpModule.cmake)

add_library(${PROJECT_NAME} STATIC
  help.h helpbrowser.cpp helpbrowser.h helpcontext.cpp helpdoc.cpp helpdoc.h
  helpregistry.cpp helpregistry.h helpsearch.cpp helpsearch.h helpwindow.cpp
  helpwindow.h)
set_target_properties(${PROJECT_NAME} PROPERTIES AUTOMOC ON)
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(${PROJECT_NAME} PUBLIC Qt6::Widgets)

# Переводы окна -- тем же порядком, что у остальных библиотек программы.
if(COMMAND target_setup_translations)
  target_setup_translations(${PROJECT_NAME} help.h helpbrowser.cpp helpcontext.cpp helpwindow.cpp)
endif()

option(HELP_BUILD_TESTS "Собирать тесты библиотеки справки" ON)
if(HELP_BUILD_TESTS AND BUILD_TESTING)
  add_subdirectory(tests)
endif()
