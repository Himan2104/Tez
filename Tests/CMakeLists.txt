# Boot tests. Run them with: ctest --test-dir <build folder> --output-on-failure

add_executable(tez-boot-core BootCore.cxx)
target_link_libraries(tez-boot-core PRIVATE Tez::ECS)
add_test(NAME boot-core COMMAND tez-boot-core)

add_executable(tez-boot-render BootRender.cxx)
target_link_libraries(tez-boot-render PRIVATE Tez::Application)
add_test(NAME boot-render COMMAND tez-boot-render)

# The expected output depends on whether this build lets chunks grow (see Core).
add_executable(tez-chunk-growth ChunkGrowth.cxx)
target_link_libraries(tez-chunk-growth PRIVATE Tez::Core)
add_test(NAME chunk-growth COMMAND tez-chunk-growth)
add_test(NAME chunk-growth-raw COMMAND tez-chunk-growth raw)
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR TEZ_ALLOW_MEMORY_CHUNK_RESIZE)
    set(CHUNK_GROWTH_OUTPUT "\\[WARNING\\] Memory chunk 'ChunkGrowthTest' grew from 1024")
else()
    set(CHUNK_GROWTH_OUTPUT "\\[ASSERT\\] Memory chunk 'ChunkGrowthTest' is full at 1024")
endif()
set_tests_properties(chunk-growth chunk-growth-raw PROPERTIES PASS_REGULAR_EXPRESSION "${CHUNK_GROWTH_OUTPUT}")

set_tests_properties(boot-core boot-render chunk-growth chunk-growth-raw PROPERTIES TIMEOUT 120)

# The validation layer prints to stdout. A missing layer counts as a failure too,
# or the test would pass without checking anything.
set_tests_properties(boot-render PROPERTIES
    FAIL_REGULAR_EXPRESSION "VUID-|Validation Error|\\[ERROR\\]|\\[ASSERT\\]|validation layer requested but not available"
)
