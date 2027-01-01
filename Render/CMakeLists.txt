include(${CMAKE_SOURCE_DIR}/Tez.cmake)

find_package(Vulkan REQUIRED)

tez_lib_target(Render
    SOURCES
        Runtime/Source/Renderer.cxx
        Runtime/Source/Vulkan/Device.cxx
        Runtime/Source/Vulkan/RendererImpl.cxx
        Runtime/Source/Vulkan/Error.cxx

    PUBLIC_INCLUDES Runtime/Include/Public

    PRIVATE_INCLUDES Runtime/Include/Private

    PUBLIC_DEPENDENCIES
        Tez::Core
        Tez::ECS
        Vulkan::Vulkan
)

# The public Systems.hxx uses GLM swizzle members (.xyz()); GLM keeps them
# off by default, so force them on for every consumer of the headers.
target_compile_definitions(tez-render PUBLIC GLM_FORCE_SWIZZLE)

# --- Shader pipeline: Slang -> SPIR-V -> embedded header ----------------------
# slangc is not packaged system-wide here, so hint at the local install first.
find_program(SLANGC_EXECUTABLE NAMES slangc HINTS "$ENV{HOME}/opt/slang" REQUIRED)

set(RENDER_SHADER_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/Generated)
set(RENDER_SHADER_ENTRIES
    Runtime/Shaders/base.slang:Base
)

foreach(SHADER_ENTRY IN LISTS RENDER_SHADER_ENTRIES)
    string(REPLACE ":" ";" SHADER_PARTS ${SHADER_ENTRY})
    list(GET SHADER_PARTS 0 SHADER_FILE)
    list(GET SHADER_PARTS 1 SHADER_SYMBOL)
    set(SHADER_SPV ${RENDER_SHADER_GENERATED}/${SHADER_SYMBOL}.spv)
    set(SHADER_HEADER ${RENDER_SHADER_GENERATED}/${SHADER_SYMBOL}Spv.hxx)

    # Entry points (baseVS/baseFS) are auto-detected from the [shader(...)]
    # attributes; both ship in the single SPIR-V module.
    add_custom_command(
        OUTPUT ${SHADER_HEADER}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${RENDER_SHADER_GENERATED}
        COMMAND ${SLANGC_EXECUTABLE} -target spirv -o ${SHADER_SPV}
                ${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_FILE}
        COMMAND ${CMAKE_COMMAND} -DIN=${SHADER_SPV} -DOUT=${SHADER_HEADER}
                -DSYMBOL=${SHADER_SYMBOL} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/spv2c.cmake
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_FILE}
                ${CMAKE_CURRENT_SOURCE_DIR}/cmake/spv2c.cmake
        COMMENT "Render: ${SHADER_FILE} -> SPIR-V -> ${SHADER_SYMBOL}Spv.hxx"
        VERBATIM
    )

    list(APPEND RENDER_SHADER_HEADERS ${SHADER_HEADER})
endforeach()

add_custom_target(tez-render-shaders ALL DEPENDS ${RENDER_SHADER_HEADERS})
target_include_directories(tez-render PRIVATE ${RENDER_SHADER_GENERATED})
add_dependencies(tez-render tez-render-shaders)
