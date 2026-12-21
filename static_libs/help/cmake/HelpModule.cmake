#[[
 Справка модуля: каталог doc/ рядом с исходниками цели -> ресурсы :/help/<id>/.

   help_add_module(<цель> [DIR <каталог>])

 В каталоге (по умолчанию doc/):
   help.json           {"id": "...", "title": "...", "group": "...", "order": N, "pages": [...]}
   <язык>/*.md         страницы (сейчас ru/), первая -- index.md
   <язык>/images/*     снимки и значки
 Прочее (tools/ и т.п.) в ресурсы не попадает. Каталоги всех модулей
 собираются в глобальное свойство HELP_DOC_DIRS -- для проверки ссылок.
]]
function(help_add_module TARGET)
  cmake_parse_arguments(ARG "" "DIR" "" ${ARGN})
  if(NOT ARG_DIR)
    set(ARG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/doc")
  endif()
  get_filename_component(ARG_DIR "${ARG_DIR}" ABSOLUTE)
  if(NOT EXISTS "${ARG_DIR}/help.json")
    message(FATAL_ERROR "help_add_module(${TARGET}): no ${ARG_DIR}/help.json")
  endif()
  file(READ "${ARG_DIR}/help.json" json)
  string(JSON id GET "${json}" id)
  # Изменения help.json (страницы, порядок) -- пересборка ресурсов.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ARG_DIR}/help.json")

  file(GLOB pages CONFIGURE_DEPENDS "${ARG_DIR}/*/*.md")
  file(GLOB images CONFIGURE_DEPENDS "${ARG_DIR}/*/images/*")
  set(files "${ARG_DIR}/help.json" ${pages} ${images})
  list(FILTER files EXCLUDE REGEX "/tools/")

  qt_add_resources(${TARGET} "help_${id}" PREFIX "/help/${id}" BASE "${ARG_DIR}" FILES ${files})
  set_property(GLOBAL APPEND PROPERTY HELP_DOC_DIRS "${ARG_DIR}")
endfunction()

#[[
 Проверка справки всех модулей (ссылки, разделы, картинки, привязки) --
 тестом ctest. Звать после всех help_add_module, когда цель help_check есть.

   help_add_check_test([SOURCES <корень исходников для привязок>])
]]
function(help_add_check_test)
  cmake_parse_arguments(ARG "" "SOURCES" "" ${ARGN})
  if(NOT TARGET help_check)
    return()
  endif()
  get_property(dirs GLOBAL PROPERTY HELP_DOC_DIRS)
  if(NOT dirs)
    return()
  endif()
  set(sources)
  if(ARG_SOURCES)
    set(sources --sources "${ARG_SOURCES}")
  endif()
  add_test(NAME help_check_docs COMMAND help_check ${sources} ${dirs})
endfunction()
