CMAKE_MINIMUM_REQUIRED(VERSION 4.3)

INCLUDE(cmake/ProjectSettings.cmake)
# When building docs only we skip Conan and all C++ targets.
# This must be set before INCLUDE(cmake/Options.cmake) is called so we read
# the cache value set by the caller.
IF(NOT DOCS_ONLY)
    INCLUDE(cmake/Conan.cmake)
ENDIF()

# Set the project name to your project name, my project isn't very descriptive
PROJECT(DatalayerGenerator
        LANGUAGES CXX
        VERSION 0.0.1)

IF(NOT DEFINED CXX_STANDARD)
    SET(CMAKE_CXX_STANDARD 23)
ELSE()
    SET(CMAKE_CXX_STANDARD ${CXX_STANDARD})
ENDIF()
SET(CMAKE_CXX_STANDARD_REQUIRED ON)
SET(CMAKE_CXX_EXTENSIONS OFF)
MESSAGE("Using C++ standard ${CMAKE_CXX_STANDARD}")

INCLUDE(cmake/Options.cmake)
IF(ENABLE_TESTING AND NOT CMAKE_CROSSCOMPILING)
    LIST(APPEND CONAN_INSTALL_ARGS "-o" "datalayer-generator/*:with_tests=True")
ENDIF()
INCLUDE(cmake/StandardProjectSettings.cmake)
INCLUDE(cmake/PreventInSourceBuilds.cmake)
INCLUDE(cmake/Python.cmake)
INCLUDE(cmake/CodeFormat.cmake)
# enabled precompiled headers
INCLUDE(cmake/PrecompiledHeader.cmake)
ENABLE_PCH()

IF(ENABLE_FMT)
    ADD_COMPILE_DEFINITIONS(USE_FMT)
ENDIF()

IF(ENABLE_FILE_PERSISTENCE)
    MESSAGE("Enabled serialization file based")
    ADD_COMPILE_DEFINITIONS(USE_FILE_PERSISTENCE)
ENDIF()

IF(ENABLE_TRANSACTIONAL_UPDATES)
    MESSAGE("Enabled transactional group updates")
    ADD_COMPILE_DEFINITIONS(USE_TRANSACTIONAL_UPDATES)
ENDIF()

IF(ENABLE_TRACE_HOOKS)
    MESSAGE("Enabled trace hook call sites")
    ADD_COMPILE_DEFINITIONS(USE_TRACE_HOOKS)
ENDIF()

IF(ENABLE_IPO_PROCESSORS)
    MESSAGE("Enabled IPO processor wrappers")
    ADD_COMPILE_DEFINITIONS(USE_IPO_PROCESSORS)
ENDIF()

IF(ENABLE_OPCUA_ADAPTER)
    ADD_COMPILE_DEFINITIONS(USE_OPCUA_ADAPTER)
ENDIF()
IF(ENABLE_COAP_ADAPTER)
    ADD_COMPILE_DEFINITIONS(USE_COAP_ADAPTER)
ENDIF()
IF(ENABLE_REST_JSON_ADAPTER)
    ADD_COMPILE_DEFINITIONS(USE_REST_JSON_ADAPTER)
ENDIF()

EXECUTE_PROCESS(
        COMMAND git log -1 --format=%h
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
        OUTPUT_VARIABLE GIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
)

CONFIGURE_FILE("templates/version.hpp.in" "${CMAKE_BINARY_DIR}/generated/include/version.hpp" ESCAPE_QUOTES)

# Link this 'library' to set the c++ standard / compile-time options requested
ADD_LIBRARY(project_options INTERFACE)
TARGET_COMPILE_FEATURES(project_options INTERFACE cxx_std_${CMAKE_CXX_STANDARD})

IF(CMAKE_CXX_COMPILER_ID MATCHES ".*Clang")
    OPTION(ENABLE_BUILD_WITH_TIME_TRACE "Enable -ftime-trace to generate time tracing .json files on clang" OFF)
    IF(ENABLE_BUILD_WITH_TIME_TRACE)
        TARGET_COMPILE_OPTIONS(project_options INTERFACE -ftime-trace)
    ENDIF()
ENDIF()

# Link this 'library' to use the warnings specified in CompilerWarnings.cmake
ADD_LIBRARY(project_warnings INTERFACE)

# enable cache system
INCLUDE(cmake/Cache.cmake)

# standard compiler warnings
INCLUDE(cmake/CompilerWarnings.cmake)
SET_PROJECT_WARNINGS(project_warnings)

# sanitizer options if supported by compiler
INCLUDE(cmake/Sanitizers.cmake)
ENABLE_SANITIZERS(project_options)

# enable doxygen
INCLUDE(cmake/Doxygen.cmake)
SETUP_DOXYGEN()

# allow for static analysis options
INCLUDE(cmake/StaticAnalyzers.cmake)

# documentation generation
IF(ENABLE_DOCS)
    ADD_SUBDIRECTORY(docs)
ENDIF()

IF(DOCS_ONLY)
    RETURN()
ENDIF()

# Very basic PCH example
IF(ENABLE_PCH)
    # This sets a global PCH parameter, each project will build its own PCH, which is a good idea if any #define's change
    #
    # consider breaking this out per project as necessary
    TARGET_PRECOMPILE_HEADERS(
            project_options
            INTERFACE
            <vector>
            <string>
            <map>
            <utility>)
ENDIF()

ADD_SUBDIRECTORY(src)

INCLUDE(CMakePackageConfigHelpers)

CONFIGURE_PACKAGE_CONFIG_FILE(
    cmake/DataLayerGeneratorConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/DataLayerGeneratorConfig.cmake
    INSTALL_DESTINATION lib/cmake/DataLayerGenerator
)

WRITE_BASIC_PACKAGE_VERSION_FILE(
    ${CMAKE_CURRENT_BINARY_DIR}/DataLayerGeneratorConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

INSTALL(
    TARGETS DataLayerGenerator
    EXPORT DataLayerGeneratorTargets
)
INSTALL(
    DIRECTORY src/include/
    DESTINATION include
)
INSTALL(
    DIRECTORY src/generator/
    DESTINATION res/generator
    PATTERN __pycache__ EXCLUDE
    PATTERN *.pyc EXCLUDE
)
INSTALL(
    DIRECTORY src/template/
    DESTINATION res/template
)
INSTALL(
    FILES cmake/DataLayerGeneratorHelpers.cmake
    DESTINATION lib/cmake/DataLayerGenerator
)
INSTALL(
    FILES LICENSE
    DESTINATION licenses
)
INSTALL(
    EXPORT DataLayerGeneratorTargets
    FILE DataLayerGeneratorTargets.cmake
    NAMESPACE DataLayerGenerator::
    DESTINATION lib/cmake/DataLayerGenerator
)
INSTALL(
    FILES
    ${CMAKE_CURRENT_BINARY_DIR}/DataLayerGeneratorConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/DataLayerGeneratorConfigVersion.cmake
    DESTINATION lib/cmake/DataLayerGenerator
)

IF(CMAKE_CROSSCOMPILING)
    IF(ENABLE_FUZZING)
        MESSAGE(FATAL_ERROR "ENABLE_FUZZING requires a native host build.")
    ENDIF()
    MESSAGE("Test are not built for GCC ARM toolchain!")
    RETURN()
ENDIF()

IF(ENABLE_TESTING OR ENABLE_BENCHMARKS OR ENABLE_FUZZING)
    ENABLE_TESTING()
    ADD_SUBDIRECTORY(test)
ENDIF()
