# The utility layer is entirely header-only: every one of these types is a thin
# wrapper that must inline away completely, so there is nothing to compile
# separately. It is still a named target rather than a bare include directory,
# so that dependents state what they use.

add_library(hidswitch_util INTERFACE)
add_library(hidswitch::util ALIAS hidswitch_util)

target_include_directories(hidswitch_util INTERFACE "${PROJECT_SOURCE_DIR}/include")

target_link_libraries(hidswitch_util INTERFACE hidswitch::project_options)
