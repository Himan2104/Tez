# CMakeLists.txt for GameApplication

add_executable(tez-game-application
    Runtime/Source/Main.cxx
    Runtime/Source/VulkanClientApplication.cxx
)

target_include_directories(tez-game-application PRIVATE
    Runtime/Include/Public
)

target_link_libraries(tez-game-application PRIVATE
    Tez::Application
)
