# Boot tests. Run them with: ctest --test-dir <build folder> --output-on-failure

add_executable(tez-boot-core BootCore.cxx)
target_link_libraries(tez-boot-core PRIVATE Tez::ECS)
add_test(NAME boot-core COMMAND tez-boot-core)

add_executable(tez-boot-render BootRender.cxx)
target_link_libraries(tez-boot-render PRIVATE Tez::Application)
add_test(NAME boot-render COMMAND tez-boot-render)

set_tests_properties(boot-core boot-render PROPERTIES TIMEOUT 120)

# The validation layer prints to stdout. A missing layer counts as a failure too,
# or the test would pass without checking anything.
set_tests_properties(boot-render PROPERTIES
    FAIL_REGULAR_EXPRESSION "VUID-|Validation Error|\\[ERROR\\]|\\[ASSERT\\]|validation layer requested but not available"
)
