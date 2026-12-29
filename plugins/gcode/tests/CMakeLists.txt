# Тесты того в gcode, что проверяется без программы.
find_package(Qt6 REQUIRED COMPONENTS Gui Test)

add_executable(gcode_test_skew test_skew.cpp)
set_target_properties(gcode_test_skew PROPERTIES AUTOMOC ON)
target_include_directories(gcode_test_skew PRIVATE ..)
target_link_libraries(gcode_test_skew PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME gcode_skew COMMAND gcode_test_skew)

# Проверка готовых УП: не едет ли фреза сквозь материал.
add_executable(gcode_check gcode_check.cpp)
target_link_libraries(gcode_check PRIVATE Geo::Geo Qt6::Gui)

# Программа целиком: УП каждого вида строятся командной строкой и проверяются.
# Весь набор -- check_variants.sh без QUICK.
find_package(Python3 COMPONENTS Interpreter)
# Плагины обработок не включают заголовков и не линкуют целей друг друга.
if(Python3_FOUND)
    add_test(NAME gcode_plugins_independent
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_independent.py ${CMAKE_SOURCE_DIR}/plugins)
endif()
if(UNIX AND NOT APPLE AND Python3_FOUND)
    add_test(NAME gcode_variants
        COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/check_variants.sh $<TARGET_FILE_DIR:GGEasy> ${CMAKE_CURRENT_BINARY_DIR}/variants)
    set_tests_properties(gcode_variants PROPERTIES ENVIRONMENT "QUICK=1" TIMEOUT 300)
endif()
