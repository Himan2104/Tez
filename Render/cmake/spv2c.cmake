# Embeds a compiled SPIR-V binary into a C++ header as a namespace-scope inline
# byte array, so the shader payload ships inside the tez-render library.
#
# Usage:
#   cmake -DIN=<file.spv> -DOUT=<file.hxx> -DSYMBOL=<BaseVert> -P spv2c.cmake

if(NOT DEFINED IN OR NOT DEFINED OUT OR NOT DEFINED SYMBOL)
    message(FATAL_ERROR "spv2c.cmake requires IN, OUT and SYMBOL definitions.")
endif()

file(READ ${IN} HEX_DATA HEX)
string(REGEX REPLACE "(..)" "0x\\1, " BODY ${HEX_DATA})

file(WRITE ${OUT}
"#pragma once

#include <Tez/Core/Types.hxx>

namespace Tez::Render
{

///
/// @brief Compiled SPIR-V payload for the ${SYMBOL} shader.
///
alignas(16) inline const UInt8 k${SYMBOL}SpvData[] = {
    ${BODY}
};

///
/// @brief Size in bytes of the ${SYMBOL} SPIR-V payload.
///
inline constexpr SizeT k${SYMBOL}SpvSize = sizeof(k${SYMBOL}SpvData);

} // namespace Tez::Render
")
