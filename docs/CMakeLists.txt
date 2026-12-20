# docs/CMakeLists.txt
#
# Build dependencies (Python packages):
#   uv venv
#   uv pip install --python .venv/bin/python sphinx sphinx-rtd-theme breathe sphinx-copybutton sphinxcontrib-mermaid
#
# Targets produced:
#   Doxygen   — generates XML from src/include/ headers
#   Sphinx    — renders HTML documentation (depends on Doxygen)
#
# Neither target is in ALL by default. Build explicitly:
#   cmake --build <build> --target Sphinx

SET(CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake/Modules")

FIND_PACKAGE(Doxygen REQUIRED)
FIND_PACKAGE(Sphinx REQUIRED)

# ---------------------------------------------------------------------------
# Doxygen — generates XML consumed by Breathe / Sphinx
# ---------------------------------------------------------------------------
FILE(GLOB_RECURSE PROJECT_PUBLIC_HEADERS "${PROJECT_SOURCE_DIR}/src/include/*.h")

SET(DOXYGEN_INPUT_DIR  "${PROJECT_SOURCE_DIR}/src/include")
SET(DOXYGEN_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/doxygen")
SET(DOXYGEN_INDEX_FILE "${DOXYGEN_OUTPUT_DIR}/xml/index.xml")
SET(DOXYFILE_IN        "${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile.in")
SET(DOXYFILE_OUT       "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile")

CONFIGURE_FILE(${DOXYFILE_IN} ${DOXYFILE_OUT} @ONLY)
FILE(MAKE_DIRECTORY ${DOXYGEN_OUTPUT_DIR})

ADD_CUSTOM_COMMAND(
    OUTPUT  "${DOXYGEN_INDEX_FILE}"
    DEPENDS ${PROJECT_PUBLIC_HEADERS}
    COMMAND "${DOXYGEN_EXECUTABLE}" "${DOXYFILE_OUT}"
    MAIN_DEPENDENCY "${DOXYFILE_OUT}" "${DOXYFILE_IN}"
    COMMENT "Generating Doxygen XML from src/include/"
    VERBATIM
)

# Not in ALL — only built when Sphinx target is requested
ADD_CUSTOM_TARGET(Doxygen DEPENDS "${DOXYGEN_INDEX_FILE}")

# ---------------------------------------------------------------------------
# Sphinx — renders RST + Breathe (Doxygen XML) → HTML
# ---------------------------------------------------------------------------
SET(SPHINX_BUILD      "${CMAKE_CURRENT_BINARY_DIR}/sphinx")
# Stage the sources in the build tree so the generated model page is never
# written into the maintained documentation source directory.
SET(SPHINX_SOURCE     "${CMAKE_CURRENT_BINARY_DIR}/sphinx-source")
SET(SPHINX_INDEX_FILE "${SPHINX_BUILD}/index.html")

# Collect all RST source files so Sphinx is re-triggered on any change
FILE(GLOB_RECURSE SPHINX_RST_FILES "${CMAKE_CURRENT_SOURCE_DIR}/*.rst")
FILE(GLOB_RECURSE MODEL_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/model/*")
FILE(GLOB GENERATOR_PYTHON_FILES
     "${PROJECT_SOURCE_DIR}/src/generator/*.py")

SET(MODEL_DOCUMENTATION_FILE "${SPHINX_SOURCE}/model.generated.rst")

ADD_CUSTOM_COMMAND(
    OUTPUT "${MODEL_DOCUMENTATION_FILE}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${SPHINX_SOURCE}"
    COMMAND "${Python_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/src/generator/modelDocumentation.py"
            --model-dir "${PROJECT_SOURCE_DIR}/src/model"
            --schema-dir "${PROJECT_SOURCE_DIR}/src/generator"
            --output "${MODEL_DOCUMENTATION_FILE}"
    DEPENDS
        "${PROJECT_SOURCE_DIR}/src/generator/modelDocumentation.py"
        ${GENERATOR_PYTHON_FILES}
        "${PROJECT_SOURCE_DIR}/src/generator/schema.json"
        ${MODEL_FILES}
    COMMENT "Generating RST reference from src/model"
    VERBATIM
)

ADD_CUSTOM_COMMAND(
    OUTPUT  "${SPHINX_INDEX_FILE}"
    # Refresh maintained pages without deleting the generated model reference.
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}" "${SPHINX_SOURCE}"
    COMMAND "${SPHINX_BUILD_EXECUTABLE}"
            -b html
            "-Dbreathe_projects.DataLayerGenerator=${DOXYGEN_OUTPUT_DIR}/xml"
            -Dhtml_theme=sphinx_rtd_theme
            "${SPHINX_SOURCE}"
            "${SPHINX_BUILD}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS
        ${SPHINX_RST_FILES}
        "${CMAKE_CURRENT_SOURCE_DIR}/conf.py"
        "${MODEL_DOCUMENTATION_FILE}"
        "${DOXYGEN_INDEX_FILE}"
    COMMENT "Generating HTML documentation with Sphinx"
    VERBATIM
)

# Not in ALL — build explicitly with: cmake --build <dir> --target Sphinx
ADD_CUSTOM_TARGET(Sphinx DEPENDS "${SPHINX_INDEX_FILE}")

# Make Sphinx depend on Doxygen so the two targets can be built independently
ADD_DEPENDENCIES(Sphinx Doxygen)

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
INCLUDE(GNUInstallDirs)
INSTALL(DIRECTORY "${SPHINX_BUILD}"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}"
        OPTIONAL)
