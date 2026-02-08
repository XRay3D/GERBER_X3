#[[
 Author    :  Damir Bakiev
 Version   :  na
 Date      :  ХХ ХХХ 2025
 Website   :  na
 Copyright :  Damir Bakiev 2016-2025
 License   :
 Use, modification & distribution is subject to Boost Software License Ver 1.
 http://www.boost.org/LICENSE_1_0.txt
]]
cmake_minimum_required(VERSION 3.30.0 FATAL_ERROR)

project(cavalier_contours LANGUAGES CXX)

# Поиск необходимых инструментов
find_program(CARGO cargo REQUIRED)
find_program(CBINDGEN cbindgen REQUIRED)

# Включаем модуль FetchContent
include(FetchContent)

# Настраиваем загрузку Rust проекта
FetchContent_Declare(
  rust_cavalier_contours
  GIT_REPOSITORY https://github.com/jbuckmccready/cavalier_contours.git
  GIT_TAG master
  # Или используйте локальный путь для разработки: SOURCE_DIR
  # ${CMAKE_CURRENT_SOURCE_DIR}/../rust-math-lib
  GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(rust_cavalier_contours)

# 1. Получаем путь к исходникам Rust
FetchContent_GetProperties(rust_cavalier_contours SOURCE_DIR RUST_SRC)

# 1. Собираем Rust библиотеку
set(RUST_CAVALIER_CONTOURS_PATH
    ${rust_cavalier_contours_SOURCE_DIR}/target/release/libcavalier_contours_ffi${CMAKE_SHARED_LIBRARY_SUFFIX}
)
set(RUST_CAVALIER_CONTOURS_HEADER
    ${CMAKE_CURRENT_LIST_DIR}/cavalier_contours_ffi.hpp)

add_custom_command(
  OUTPUT ${RUST_CAVALIER_CONTOURS_PATH}
  COMMAND ${CARGO} build --release -p cavalier_contours_ffi
  WORKING_DIRECTORY ${RUST_SRC}
  COMMENT "Building Rust library")

add_custom_command(
  OUTPUT ${RUST_CAVALIER_CONTOURS_HEADER}
  COMMAND ${CBINDGEN} --crate cavalier_contours_ffi -l c++ --output
          ${RUST_CAVALIER_CONTOURS_HEADER}
  # COMMAND ${CBINDGEN} cbindgen --crate cavalier_contours_ffi -l c++
  WORKING_DIRECTORY ${RUST_SRC}
  COMMENT "Building Rust library")

add_custom_target(rust_build ALL DEPENDS ${RUST_CAVALIER_CONTOURS_PATH}
                                         ${RUST_CAVALIER_CONTOURS_HEADER})

# ##############################################################################
file(GLOB HEADERS *.h)
file(GLOB SOURCES *.cpp)

add_library(${PROJECT_NAME} STATIC ${HEADERS} ${SOURCES}
                                   ${RUST_CAVALIER_CONTOURS_HEADER})
add_dependencies(${PROJECT_NAME} rust_build)

# 1. Линкуем с Rust библиотекой
target_link_libraries(${PROJECT_NAME} PRIVATE ${RUST_CAVALIER_CONTOURS_PATH})

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(${PROJECT_NAME} PUBLIC Qt6::Widgets)
