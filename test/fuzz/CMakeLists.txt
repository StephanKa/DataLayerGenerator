IF(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	MESSAGE(FATAL_ERROR "ENABLE_FUZZING requires Clang with libFuzzer support.")
ENDIF()

IF(NOT ENABLE_FILE_PERSISTENCE)
	MESSAGE(FATAL_ERROR "ENABLE_FUZZING requires ENABLE_FILE_PERSISTENCE=ON.")
ENDIF()

INCLUDE(CheckCXXSourceCompiles)
SET(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer,address,undefined")
SET(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=fuzzer,address,undefined")
CHECK_CXX_SOURCE_COMPILES("
extern \"C\" int LLVMFuzzerTestOneInput(const unsigned char *, unsigned long)
{
    return 0;
}

int main()
{
    return 0;
}" DATALAYER_HAS_FUZZER_SANITIZERS)
UNSET(CMAKE_REQUIRED_FLAGS)
UNSET(CMAKE_REQUIRED_LINK_OPTIONS)
IF(NOT DATALAYER_HAS_FUZZER_SANITIZERS)
	MESSAGE(FATAL_ERROR "The selected Clang compiler does not support libFuzzer with ASan and UBSan.")
ENDIF()

ADD_EXECUTABLE(journal_backend_fuzz journalBackendFuzz.cpp)
TARGET_INCLUDE_DIRECTORIES(journal_backend_fuzz PRIVATE "${PROJECT_SOURCE_DIR}/src/include")
TARGET_LINK_LIBRARIES(journal_backend_fuzz PRIVATE project_options project_warnings)
TARGET_COMPILE_OPTIONS(journal_backend_fuzz PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
TARGET_LINK_OPTIONS(journal_backend_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
