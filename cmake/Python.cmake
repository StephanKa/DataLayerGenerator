FIND_PACKAGE(Python COMPONENTS Interpreter REQUIRED)
FIND_PROGRAM(UV_EXECUTABLE NAMES uv REQUIRED)

IF(ENABLE_VENV)
    IF(NOT EXISTS "${CMAKE_BINARY_DIR}/.venv/pyvenv.cfg")
        EXECUTE_PROCESS(
            COMMAND ${UV_EXECUTABLE} venv --python ${Python_EXECUTABLE} ${CMAKE_BINARY_DIR}/.venv
            COMMAND_ERROR_IS_FATAL ANY
        )
        SET(_UV_VENV_CREATED TRUE)
    ENDIF()
    SET(ENV{VIRTUAL_ENV} ${CMAKE_BINARY_DIR}/.venv)
    SET(Python_FIND_VIRTUALENV FIRST)
    UNSET(Python_EXECUTABLE)
    FIND_PACKAGE(Python COMPONENTS Interpreter Development REQUIRED)

    SET(_UV_STAMP "${CMAKE_BINARY_DIR}/.uv_requirements.stamp")
    SET(_UV_REQUIREMENTS "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/requirements.txt")
    IF(EXISTS "${_UV_STAMP}")
        FILE(READ "${_UV_STAMP}" _UV_STAMP_PYTHON)
    ENDIF()
    IF(_UV_VENV_CREATED OR NOT EXISTS "${_UV_STAMP}" OR "${_UV_REQUIREMENTS}" IS_NEWER_THAN "${_UV_STAMP}"
       OR NOT "${_UV_STAMP_PYTHON}" STREQUAL "${Python_EXECUTABLE}")
        EXECUTE_PROCESS(
            COMMAND ${UV_EXECUTABLE} pip install --python ${Python_EXECUTABLE} --upgrade -r "${_UV_REQUIREMENTS}"
            COMMAND_ERROR_IS_FATAL ANY
        )
        FILE(WRITE "${_UV_STAMP}" "${Python_EXECUTABLE}")
    ENDIF()
    UNSET(_UV_STAMP)
    UNSET(_UV_STAMP_PYTHON)
    UNSET(_UV_REQUIREMENTS)
    UNSET(_UV_VENV_CREATED)
ENDIF()

EXECUTE_PROCESS(
    COMMAND ${Python_EXECUTABLE} -c "import flask, jinja2, jsonschema, yaml"
    RESULT_VARIABLE _PYTHON_IMPORT_RESULT
)
IF(NOT _PYTHON_IMPORT_RESULT EQUAL 0)
    MESSAGE(FATAL_ERROR
        "Generator dependencies are missing from ${Python_EXECUTABLE}. Install src/generator/requirements.txt with uv, or configure with ENABLE_VENV=ON.")
ENDIF()
UNSET(_PYTHON_IMPORT_RESULT)
