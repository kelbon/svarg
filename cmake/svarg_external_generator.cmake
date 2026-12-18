# Builds an executable of a CMake project separately (ExternalProject) in Release
#
# Usage:
#   svarg_external_generator(
#       NAME                my_generator                # name of the ExternalProject target
#       SOURCE_DIR          ${CMAKE_CURRENT_SOURCE_DIR}
#       EXECUTABLE          my-gen                      # target of the top-level CMakeLists.txt
#       EXECUTABLE_VARIABLE MY_GEN_EXECUTABLE           # cache variable set to the path of the executable
#       OPTIONS             "MY_GENERATOR_ONLY ON"      # optional, as in CPMAddPackage
#       SHARED_PACKAGES     svarg BOOST                 # optional, already added CPM packages, passed as
#                                                       # CPM_<pkg>_SOURCE
#       BUILD_ALWAYS        ON                          # optional, default OFF
#   )
#
#   add_custom_command(... COMMAND ${MY_GEN_EXECUTABLE} ... DEPENDS my_generator ${MY_GEN_EXECUTABLE})

include_guard(GLOBAL)
include(ExternalProject)

function(svarg_external_generator)
    set(oneValueArgs NAME SOURCE_DIR EXECUTABLE EXECUTABLE_VARIABLE BUILD_ALWAYS)
    set(multiValueArgs OPTIONS SHARED_PACKAGES)
    cmake_parse_arguments(ARGS "" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    # билд каждой версии в отдельную папку - без отдельной папки возникает ошибка cmake
    string(SHA1 source_hash "${ARGS_SOURCE_DIR}")
    string(SUBSTRING "${source_hash}" 0 8 source_hash)
    set(binary_dir "${CMAKE_CURRENT_BINARY_DIR}/${ARGS_NAME}_${source_hash}")
    list(TRANSFORM ARGS_OPTIONS REPLACE "^([^ ]+) (.*)$" "-D\\1=\\2" OUTPUT_VARIABLE options)
    set(args -DCMAKE_BUILD_TYPE=Release ${options})
    if(NOT CMAKE_CROSSCOMPILING)
        list(APPEND args -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER} -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
    endif()
    # настройки сборки, которые нужны и генератору: кеш компиляции, политика для старых зависимостей
    foreach(var CMAKE_C_COMPILER_LAUNCHER CMAKE_CXX_COMPILER_LAUNCHER CMAKE_POLICY_VERSION_MINIMUM)
        if(DEFINED ${var})
            list(APPEND args -D${var}=${${var}})
        endif()
    endforeach()
    if(CPM_SOURCE_CACHE)
        list(APPEND args -DCPM_SOURCE_CACHE=${CPM_SOURCE_CACHE})
    endif()
    # общие зависимости уже скачаны: не скачивать их второй раз
    foreach(pkg IN LISTS ARGS_SHARED_PACKAGES)
        if(${pkg}_SOURCE_DIR)
            list(APPEND args -DCPM_${pkg}_SOURCE=${${pkg}_SOURCE_DIR})
        endif()
    endforeach()
    set(exe "${binary_dir}/${ARGS_EXECUTABLE}${CMAKE_EXECUTABLE_SUFFIX}")
    ExternalProject_Add(${ARGS_NAME}
        SOURCE_DIR "${ARGS_SOURCE_DIR}"
        BINARY_DIR "${binary_dir}"
        CMAKE_ARGS ${args}
        BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release --target ${ARGS_EXECUTABLE}
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS "${exe}"
        BUILD_ALWAYS ${ARGS_BUILD_ALWAYS}
    )
    set(${ARGS_EXECUTABLE_VARIABLE} "${exe}" CACHE INTERNAL "${ARGS_EXECUTABLE} built by ${ARGS_NAME}")
endfunction()
