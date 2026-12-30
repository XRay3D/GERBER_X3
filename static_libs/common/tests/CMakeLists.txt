# Тесты общего, которое проверяется без программы.
find_package(Qt6 REQUIRED COMPONENTS Test)

# Раскладка скриптов в папку данных: обновление, правки пользователя, перенос.
add_executable(common_test_paths test_paths.cpp ../paths.cpp)
set_target_properties(common_test_paths PROPERTIES AUTOMOC ON)
target_include_directories(common_test_paths PRIVATE ..)
target_link_libraries(common_test_paths PRIVATE Qt6::Core Qt6::Test)
add_test(NAME common_paths COMMAND common_test_paths)
