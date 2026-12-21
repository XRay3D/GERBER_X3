# Снимки для справки: LD_PRELOAD-библиотека к GGEasy (make-screenshots.sh).
# Не собирается по умолчанию -- только целью ggeasy_shooter.
add_library(ggeasy_shooter SHARED EXCLUDE_FROM_ALL shooter.cpp)
target_link_libraries(ggeasy_shooter PRIVATE Qt6::Widgets)
target_link_ggcore(ggeasy_shooter)
set_target_properties(ggeasy_shooter PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
