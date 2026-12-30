# Тесты общего, которое проверяется без программы.
find_package(Qt6 REQUIRED COMPONENTS Test)

# Раскладка скриптов в папку данных: обновление, правки пользователя, перенос.
add_executable(common_test_paths test_paths.cpp ../paths.cpp)
set_target_properties(common_test_paths PROPERTIES AUTOMOC ON)
target_include_directories(common_test_paths PRIVATE ..)
target_link_libraries(common_test_paths PRIVATE Qt6::Core Qt6::Test)
add_test(NAME common_paths COMMAND common_test_paths)

# Редактор текста и подсветка скриптов.
add_executable(common_test_codeeditor test_codeeditor.cpp)
set_target_properties(common_test_codeeditor PROPERTIES AUTOMOC ON)
target_include_directories(common_test_codeeditor PRIVATE ..)
target_compile_definitions(common_test_codeeditor PRIVATE SOURCE_ROOT="${PROJECT_SOURCE_DIR}/../..")
target_link_libraries(common_test_codeeditor PRIVATE ggcore Qt6::Widgets Qt6::Test)
add_test(NAME common_codeeditor COMMAND common_test_codeeditor)
set_tests_properties(common_codeeditor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
