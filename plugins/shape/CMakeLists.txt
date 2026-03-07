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
cmake_minimum_required(VERSION 4.00 FATAL_ERROR)

project(shape)

file(GLOB HEADERS *.h)
file(GLOB SOURCES *.cpp)
# file(GLOB UIS *.ui)

add_library(${PROJECT_NAME} STATIC ${HEADERS} ${SOURCES} # ${UIS}
)

target_link_libraries(${PROJECT_NAME} PRIVATE gi Qt6::Widgets)

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})

if(Enable_Circle)
  add_subdirectory(circle)
endif()

if(Enable_Circlearc)
  add_subdirectory(circlearc)
endif()

if(Enable_Polyline)
  add_subdirectory(polyline)
endif()

if(Enable_Rectangle)
  add_subdirectory(rectangle)
endif()

if(Enable_Text)
  add_subdirectory(text)
endif()
