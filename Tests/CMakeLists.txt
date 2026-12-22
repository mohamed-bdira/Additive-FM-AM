file(GLOB CORTEXIA_TEST_SOURCES CONFIGURE_DEPENDS "*.cpp" "*.h")
add_executable(CortexiaTests ${CORTEXIA_TEST_SOURCES})

# The plugin's shared-code library already contains the compiled JUCE modules, so the tests
# borrow its include paths and definitions and only link against it.
target_include_directories(CortexiaTests PRIVATE $<TARGET_PROPERTY:Cortexia,INCLUDE_DIRECTORIES>)
target_compile_definitions(CortexiaTests PRIVATE $<TARGET_PROPERTY:Cortexia,COMPILE_DEFINITIONS>)
target_link_libraries(CortexiaTests PRIVATE Cortexia cortexia_compile_flags)

add_test(NAME CortexiaTests COMMAND CortexiaTests)
