cmake_minimum_required(VERSION 3.24)
project(EmeraldLegacyLauncher
    VERSION 2.0.0
    DESCRIPTION "LCE Emerald Launcher" #neo: very descriptive ikr
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
option(EMERALD_USE_SYSTEM_DEPS "Prefer system-installed dependencies over FetchContent" ON)
option(EMERALD_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(cmake/Dependencies.cmake)
include(cmake/CompilerWarnings.cmake)
include(GNUInstallDirs)
set(EMERALD_LAZULI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Lazuli" CACHE PATH "Lazuli UI framework checkout")
if(EXISTS "${EMERALD_LAZULI_DIR}/CMakeLists.txt")
    add_subdirectory("${EMERALD_LAZULI_DIR}" "${CMAKE_BINARY_DIR}/Lazuli")
else()
    message(FATAL_ERROR
        "Lazuli not found at ${EMERALD_LAZULI_DIR}.")
endif()
set(EMERALD_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")
set(EMERALD_PUBLIC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/public")
set(EMERALD_UI_DOCS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/UiDocs")
if(NOT MSVC)
    set(_EMERALD_JE2BE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    set(_EMERALD_JE2BE_C_FLAGS "${CMAKE_C_FLAGS}")
    set(_EMERALD_JE2BE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    set(_EMERALD_JE2BE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    set(_EMERALD_JE2BE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
    set(_EMERALD_JE2BE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -ffunction-sections -fdata-sections")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g0")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -g0")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -g0")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO} -g0")
endif()
set(JE2BE_CORE_LCE_ONLY ON CACHE BOOL "" FORCE)
if(ANDROID)
    set(_EMERALD_PREV_BUILD_SHARED_LIBS "${BUILD_SHARED_LIBS}")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/je2be-emerald" "${CMAKE_BINARY_DIR}/je2be" EXCLUDE_FROM_ALL)
if(ANDROID)
    if(_EMERALD_PREV_BUILD_SHARED_LIBS STREQUAL "")
        unset(BUILD_SHARED_LIBS CACHE)
    else()
        set(BUILD_SHARED_LIBS "${_EMERALD_PREV_BUILD_SHARED_LIBS}" CACHE BOOL "" FORCE)
    endif()
endif()
if(NOT MSVC)
    set(CMAKE_CXX_FLAGS "${_EMERALD_JE2BE_CXX_FLAGS}")
    set(CMAKE_C_FLAGS "${_EMERALD_JE2BE_C_FLAGS}")
    set(CMAKE_CXX_FLAGS_DEBUG "${_EMERALD_JE2BE_CXX_FLAGS_DEBUG}")
    set(CMAKE_C_FLAGS_DEBUG "${_EMERALD_JE2BE_C_FLAGS_DEBUG}")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${_EMERALD_JE2BE_CXX_FLAGS_RELWITHDEBINFO}")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "${_EMERALD_JE2BE_C_FLAGS_RELWITHDEBINFO}")
endif()
add_subdirectory(src)
if(APPLE)
    target_link_options(emerald PRIVATE -Wl,-dead_strip)
elseif(NOT MSVC)
    target_link_options(emerald PRIVATE -Wl,--gc-sections)
endif()
target_compile_definitions(emerald_core PUBLIC
    EMERALD_VERSION_TEXT="v${CMAKE_PROJECT_VERSION}")
target_compile_definitions(emerald_core PUBLIC
    EMERALD_VERSION="${CMAKE_PROJECT_VERSION}")
install(TARGETS emerald
    BUNDLE DESTINATION .
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}")
option(EMERALD_BUILD_GOLDMAPPER "Build GoldMapper and refresh resources/ binaries" ON)
if(EMERALD_BUILD_GOLDMAPPER)
    set(GOLDMAPPER_CMAKE_ARGS
        "-DGOLDMAPPER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/GoldMapper"
        "-DRESOURCE_DIR=${EMERALD_RESOURCE_DIR}"
    )
    add_custom_target(goldmapper ALL
        COMMAND "${CMAKE_COMMAND}" ${GOLDMAPPER_CMAKE_ARGS}
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GoldMapper.cmake"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Building GoldMapper and refreshing resources/"
        VERBATIM
    )
    if(TARGET emerald_core)
        add_dependencies(emerald_core goldmapper)
    endif()
endif()
