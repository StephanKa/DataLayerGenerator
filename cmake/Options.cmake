# misc
OPTION(ENABLE_CACHE "Enable cache if available" ON)
OPTION(WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
OPTION(ENABLE_DOXYGEN "Enable doxygen doc builds of source" OFF)
OPTION(ENABLE_COVERAGE "Enable coverage reporting for gcc/clang" OFF)
OPTION(ENABLE_FMT "Enable fmt formatting" OFF)
OPTION(BUILD_SHARED_LIBS "Enable compilation of shared libraries" OFF)
OPTION(BUILD_EXAMPLES "Build example applications" ON)
OPTION(ENABLE_TESTING "Enable Test Builds" ON)
OPTION(ENABLE_BENCHMARKS "Build Google Benchmark targets" OFF)
OPTION(ENABLE_DOCS "Enable Sphinx/Doxygen documentation build" OFF)
OPTION(DOCS_ONLY "Skip all C++ targets and Conan — build documentation only" OFF)
OPTION(ENABLE_FILE_PERSISTENCE "Enable binary file persistence (serialization)" OFF)
OPTION(ENABLE_TRANSACTIONAL_UPDATES "Enable all-or-none group datapoint updates" OFF)
OPTION(ENABLE_TRACE_HOOKS "Enable compile-time trace hook call sites" OFF)
OPTION(ENABLE_IPO_PROCESSORS "Enable generated input-process-output processor wrappers" OFF)
OPTION(ENABLE_OPCUA_ADAPTER "Enable the OPC UA server adapter" OFF)
OPTION(ENABLE_COAP_ADAPTER "Enable the CoAP server adapter" OFF)
OPTION(ENABLE_REST_JSON_ADAPTER "Enable the REST/JSON server adapter" OFF)
OPTION(ENABLE_FUZZING "Enable Fuzzing Builds" OFF)
OPTION(ENABLE_PYBIND11 "Enable pybind11 binding generation" OFF)
OPTION(PYBIND11_DISABLE_EXTRAS "Disable pybind11 LTO and strip extras for faster development builds" OFF)
OPTION(ENABLE_VENV "Create a uv-managed Python virtual environment" OFF)

# sanitizer options
OPTION(ENABLE_SANITIZER_ADDRESS "Enable address sanitizer" OFF)
OPTION(ENABLE_SANITIZER_LEAK "Enable leak sanitizer" OFF)
OPTION(ENABLE_SANITIZER_UNDEFINED_BEHAVIOR "Enable undefined behavior sanitizer" OFF)
OPTION(ENABLE_SANITIZER_THREAD "Enable thread sanitizer" OFF)
OPTION(ENABLE_SANITIZER_MEMORY "Enable memory sanitizer" OFF)

# link time option
OPTION(ENABLE_IPO "Enable Interprocedural Optimization, aka Link Time Optimization (LTO)" OFF)

# static analyzers options
OPTION(ENABLE_CPPCHECK "Enable static analysis with cppcheck" OFF)
OPTION(ENABLE_CLANG_TIDY "Enable static analysis with clang-tidy" OFF)
OPTION(ENABLE_INCLUDE_WHAT_YOU_USE "Enable static analysis with include-what-you-use" OFF)

# Very basic PCH example
OPTION(ENABLE_PCH "Enable Precompiled Headers" OFF)
