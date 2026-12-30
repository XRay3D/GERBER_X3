# Проверка окон: библиотека загружается в саму программу (LD_PRELOAD, без
# экрана) и нажимает в ней то же, что и человек.
find_package(Qt6 REQUIRED COMPONENTS Test)
add_library(ggeasy_gui_test SHARED gui_test.cpp)
target_link_libraries(ggeasy_gui_test PRIVATE Qt6::Widgets Qt6::Test)
target_link_ggcore(ggeasy_gui_test)
set_target_properties(ggeasy_gui_test PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

foreach(name program scriptapi scriptdocs examples scripteditor debugger options)
  add_test(NAME gui_${name}
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/gui_test.sh ${name} $<TARGET_FILE:GGEasy> $<TARGET_FILE:ggeasy_gui_test>
            ${CMAKE_CURRENT_BINARY_DIR}/${name})
  set_tests_properties(gui_${name} PROPERTIES TIMEOUT 120)
endforeach()
