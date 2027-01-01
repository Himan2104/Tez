#include <Tez/Core/Memory.hxx>
#include <cstdlib>
#include <cstring>

///
/// Fills a chunk past its size. CTest checks that this logs a warning when
/// TEZ_ALLOW_MEMORY_CHUNK_RESIZE is defined and stops the application otherwise.
/// Pass "raw" to fill the free-list arena instead.
///
int main(int argc, char** argv)
{
    Tez::Chunk chunk(1024, "ChunkGrowthTest");
    if (argc > 1 && std::strcmp(argv[1], "raw") == 0)
        chunk.AllocateRaw(4096);
    else
        chunk.AllocateHandle<char>(4096);
    return 0;
}
