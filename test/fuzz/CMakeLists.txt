IF(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	MESSAGE(FATAL_ERROR "ENABLE_FUZZING requires Clang with libFuzzer support.")
ENDIF()

IF(NOT ENABLE_FILE_PERSISTENCE)
	MESSAGE(FATAL_ERROR "ENABLE_FUZZING requires ENABLE_FILE_PERSISTENCE=ON.")
ENDIF()

INCLUDE(CheckCXXCompilerFlag)
CHECK_CXX_COMPILER_FLAG("-fsanitize=fuzzer,address,undefined" DATALAYER_HAS_FUZZER_SANITIZERS)
IF(NOT DATALAYER_HAS_FUZZER_SANITIZERS)
	MESSAGE(FATAL_ERROR "The selected Clang compiler does not support libFuzzer with ASan and UBSan.")
ENDIF()

ADD_EXECUTABLE(journal_backend_fuzz journalBackendFuzz.cpp)
TARGET_INCLUDE_DIRECTORIES(journal_backend_fuzz PRIVATE "${PROJECT_SOURCE_DIR}/src/include")
TARGET_LINK_LIBRARIES(journal_backend_fuzz PRIVATE project_options project_warnings)
TARGET_COMPILE_OPTIONS(journal_backend_fuzz PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
TARGET_LINK_OPTIONS(journal_backend_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
