include(${CMAKE_SOURCE_DIR}/Tez.cmake)

tez_lib_target(Core
    SOURCES
        Runtime/Source/Log.cxx
        Runtime/Source/Memory.cxx
        Runtime/Source/String.cxx

    PUBLIC_INCLUDES Runtime/Include/Public

    PUBLIC_DEPENDENCIES
        glm::glm

)

# Chunks should be sized up front (MemTagRules). With this flag a full chunk grows and
# logs a warning; without it the application crashes. Debug builds always have it.
option(TEZ_ALLOW_MEMORY_CHUNK_RESIZE "Let memory chunks grow in non-debug builds" OFF)
target_compile_definitions(tez-core PUBLIC
    $<$<OR:$<CONFIG:Debug>,$<BOOL:${TEZ_ALLOW_MEMORY_CHUNK_RESIZE}>>:TEZ_ALLOW_MEMORY_CHUNK_RESIZE>
)
