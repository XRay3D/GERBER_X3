# Тесты самой библиотеки -- только они: разбор DXF и GUI живут выше и
# проверяются своими (см. tests/ в корне).

find_package(Qt6 REQUIRED COMPONENTS Test)

foreach(name polyline util polygon inflate cancel normalize clipopen fill mapping)
  add_executable(geo_test_${name} test_${name}.cpp)
  target_link_libraries(geo_test_${name} PRIVATE Geo::Geo Qt6::Test)
  add_test(NAME geo_${name} COMMAND geo_test_${name})
endforeach()

# Офсет эквидистантой (geo/equidistant.h) ещё не готов заменить Inflate и в
# саму библиотеку не входит -- его исходник собирается только здесь.
add_executable(geo_test_equidistant test_equidistant.cpp ../src/equidistant.cpp)
target_link_libraries(geo_test_equidistant PRIVATE Geo::Geo Qt6::Test)
add_test(NAME geo_equidistant COMMAND geo_test_equidistant)

# Отмена меряет себя относительно полного счёта, поэтому идёт дольше
# прочих; на медленной машине запас лишним не будет.
set_tests_properties(geo_cancel PROPERTIES TIMEOUT 300)
