# Project source component for the mixed ESP-IDF + Arduino build.
# Filter by extension (instead of globbing *.*) so macOS AppleDouble files
# such as src/._main.cpp are never passed to the compiler.
file(GLOB_RECURSE app_sources
    "${CMAKE_CURRENT_LIST_DIR}/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/*.cpp"
)
idf_component_register(SRCS ${app_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}")
