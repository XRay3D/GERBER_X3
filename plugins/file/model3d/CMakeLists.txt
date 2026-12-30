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
# Виды 3D-модели и строки её дерева -- общий код модулей DXF и STEP. Собирается внутрь каждого из
# них, а не в ggcore: модуль, собранный отдельно, встаёт в уже выпущенную
# программу.
cmake_minimum_required(VERSION 4.0)

project(file_model3d LANGUAGES CXX)

add_library(${PROJECT_NAME} STATIC
    layerrows.cpp layerrows.h model3d.cpp model3d.h rounding.cpp rounding.h)

target_enable_pch(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE ggcore Qt6::Widgets)
