# Project source component for the mixed ESP-IDF + Arduino build.
# Filter by extension (instead of globbing *.*) so macOS AppleDouble files
# such as src/._main.cpp are never passed to the compiler.
file(GLOB_RECURSE app_sources
    "${CMAKE_CURRENT_LIST_DIR}/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/*.cpp"
)
idf_component_register(SRCS ${app_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}")

# The TLS diagnostics in tls_client.cpp / ftps_proxy.cpp inspect mbedTLS
# connection state. Apply the private-access switch only to this component so
# other IDF components (which define it themselves) do not see a redefinition.
target_compile_definitions(${COMPONENT_LIB} PRIVATE MBEDTLS_ALLOW_PRIVATE_ACCESS)
