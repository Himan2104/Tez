include(${CMAKE_SOURCE_DIR}/Tez.cmake)

tez_lib_target(Application
    SOURCES
        Runtime/Source/IApplication.cxx
        Runtime/Source/Window.cxx
        Runtime/Source/Monitor.cxx

    PUBLIC_INCLUDES Runtime/Include/Public
    PRIVATE_INCLUDES Runtime/Include/Private

    PUBLIC_DEPENDENCIES
        Tez::Core
        Tez::ECS
        Tez::Render
        SDL3::SDL3
    )
