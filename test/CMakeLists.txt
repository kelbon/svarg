
# every file in /test/ dir matching test_*.cpp added as test

file(GLOB SVARG_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp")

foreach(test_src ${SVARG_TESTS})
    # file name without extension
    get_filename_component(test_name ${test_src} NAME_WE)

    add_executable(${test_name} ${test_src})

    target_link_libraries(${test_name} PRIVATE svarglib svarg_cxx_supportlib moko3lib)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

# отслеживаем любое изменение внутри файлов
file(GLOB TEST_SPEC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/test_specs/*")
file(GLOB TEST_SPEC_FILES2 "${CMAKE_CURRENT_SOURCE_DIR}/test_raw_links_specs/*")
file(GLOB TEST_SPEC_FILES3 "${CMAKE_CURRENT_SOURCE_DIR}/test_api/*")
set_property(
    DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${TEST_SPEC_FILES}
    ${TEST_SPEC_FILES2}
    ${TEST_SPEC_FILES3}
)
# изменение количества файлов, директории
set_property(
    DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/test_specs"
    "${CMAKE_CURRENT_SOURCE_DIR}/test_raw_links_specs"
    "${CMAKE_CURRENT_SOURCE_DIR}/test_api"
)
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/test_specs" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/test_raw_links_specs" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/test_api" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")

# код для тестов генерируется так же, как у пользователей (svarg_generate_cxx), каждый в свою папку: svarg
# форматирует всю папку вывода, а генерации идут параллельно

# test_generated - generated_api/api.yaml
svarg_generate_cxx(
    TARGET               test_generated_api
    SPECS_DIR            ${CMAKE_CURRENT_SOURCE_DIR}/generated_api
    OUT_DIR              ${CMAKE_CURRENT_BINARY_DIR}/generated_api
    SPECS                api.yaml
    STREAM_CONTENT_TYPES text/event-stream
    FORMATS              string+date=test_codecs::date object+my::point=test_codecs::my::point
    FILE_PREFIX          "#include \"test_codecs.hpp\""
)
target_include_directories(test_generated_api PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/generated_api")
target_link_libraries(test_generated PRIVATE test_generated_api)

# test_generated_names - generated_api/names.yaml в "непростом" режиме имён, разделённый на 3 .cpp (сервер и
# клиент, а единственная операция - в одной из двух остальных, другая пустая)
svarg_generate_cxx(
    TARGET                 test_generated_names_api
    SPECS_DIR              ${CMAKE_CURRENT_SOURCE_DIR}/generated_api
    OUT_DIR                ${CMAKE_CURRENT_BINARY_DIR}/generated_names
    SPECS                  names.yaml
    UNIQUE_NAMES           true
    SOURCES_PER_SPEC       3
)
target_link_libraries(test_generated_names PRIVATE test_generated_names_api)

# test_task_context - generated_api/task_context.yaml с TASK_CONTEXT: задачи обработчиков и send клиента с
# контекстом
svarg_generate_cxx(
    TARGET       test_task_context_api
    SPECS_DIR    ${CMAKE_CURRENT_SOURCE_DIR}/generated_api
    OUT_DIR      ${CMAKE_CURRENT_BINARY_DIR}/generated_task_context
    SPECS        task_context.yaml
    FILE_PREFIX  "#include \"test_task_ctx.hpp\""
    TASK_CONTEXT test_task_ctx::ctx
)
target_include_directories(test_task_context_api PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/generated_api")
target_link_libraries(test_task_context PRIVATE test_task_context_api)

# test_status_ranges - generated_api/status_ranges.yaml: ответы 2XX, 4XX
svarg_generate_cxx(
    TARGET       test_status_ranges_api
    SPECS_DIR    ${CMAKE_CURRENT_SOURCE_DIR}/generated_api
    OUT_DIR      ${CMAKE_CURRENT_BINARY_DIR}/generated_status_ranges
    SPECS        status_ranges.yaml
)
target_link_libraries(test_status_ranges PRIVATE test_status_ranges_api)
