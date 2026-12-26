# Тесты того в gcode, что проверяется без программы.
find_package(Qt6 REQUIRED COMPONENTS Gui Test)

add_executable(gcode_test_skew test_skew.cpp)
set_target_properties(gcode_test_skew PROPERTIES AUTOMOC ON)
target_include_directories(gcode_test_skew PRIVATE ..)
target_link_libraries(gcode_test_skew PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME gcode_skew COMMAND gcode_test_skew)
