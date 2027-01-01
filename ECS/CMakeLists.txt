include(${CMAKE_SOURCE_DIR}/Tez.cmake)

tez_lib_target(ECS
    SOURCES
        Runtime/Source/Database.cxx
        Runtime/Source/World.cxx

    PUBLIC_INCLUDES Runtime/Include/Public

    PUBLIC_DEPENDENCIES
        Tez::Core

)
