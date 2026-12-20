# Тесты библиотеки справки и проверка справки модулей программы.
find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(help_test test_help.cpp)
set_target_properties(help_test PROPERTIES AUTOMOC ON)
target_link_libraries(help_test PRIVATE apphelp Qt6::Test)
add_test(NAME help COMMAND help_test)
set_tests_properties(help PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Проверка ссылок: на своих данных -- без ошибок.
add_executable(help_check ../tools/help_check.cpp)
target_link_libraries(help_check PRIVATE apphelp)
add_test(NAME help_check_data COMMAND help_check ${CMAKE_CURRENT_SOURCE_DIR}/data)
