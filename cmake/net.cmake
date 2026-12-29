# Online mode for the desktop game. Other ports build without it.
option(RESTUNTS_BUILD_NET_TESTS "Build the online mode test" ON)
if(NOT CMAKE_SYSTEM_NAME MATCHES "^(Windows|Linux|Darwin)$" OR ANDROID OR EMSCRIPTEN)
    return()
endif()

set(enet_directory "${CMAKE_SOURCE_DIR}/third_party/enet")
add_library(restunts_enet STATIC
    ${enet_directory}/callbacks.c ${enet_directory}/compress.c ${enet_directory}/host.c
    ${enet_directory}/list.c ${enet_directory}/packet.c ${enet_directory}/peer.c
    ${enet_directory}/protocol.c ${enet_directory}/unix.c ${enet_directory}/win32.c)
target_include_directories(restunts_enet SYSTEM PUBLIC "${enet_directory}/include")
if(WIN32)
    target_link_libraries(restunts_enet PUBLIC winmm ws2_32)
else()
    target_compile_definitions(restunts_enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1
        HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
endif()

set(net_directory "${CMAKE_SOURCE_DIR}/src/net")
add_library(restunts_net STATIC ${net_directory}/NetStunts.cpp ${net_directory}/net_options.cpp
    ${net_directory}/net_files.cpp ${net_directory}/net_motion.cpp
    ${net_directory}/net_protocol.cpp
    ${net_directory}/net_room.cpp ${net_directory}/net_session.cpp
    ${net_directory}/net_settings.cpp ${net_directory}/net_transfer.cpp)
target_link_libraries(restunts_net PUBLIC restunts_enet)
target_compile_options(restunts_net PRIVATE -fsigned-char -Wall -Wextra)
set_target_properties(restunts_net PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)

# The screen of the room is separate, so the network can be tested without SDL.
set(imgui_directory "${CMAKE_SOURCE_DIR}/third_party/imgui")
add_library(restunts_imgui STATIC
    ${imgui_directory}/imgui.cpp ${imgui_directory}/imgui_draw.cpp
    ${imgui_directory}/imgui_tables.cpp ${imgui_directory}/imgui_widgets.cpp
    ${imgui_directory}/backends/imgui_impl_sdl3.cpp
    ${imgui_directory}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(restunts_imgui SYSTEM PUBLIC "${imgui_directory}")
target_compile_definitions(restunts_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS IMGUI_DISABLE_DEFAULT_FONT_BITMAP
    IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)
target_link_libraries(restunts_imgui PUBLIC SDL3::SDL3)
add_library(restunts_lobby STATIC ${net_directory}/net_lobby.cpp)
target_link_libraries(restunts_lobby PUBLIC restunts_imgui restunts_net)
target_compile_options(restunts_lobby PRIVATE -fsigned-char -Wall -Wextra)
set_target_properties(restunts_imgui restunts_lobby PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)

if(WIN32)
    set_target_properties(restunts PROPERTIES OUTPUT_NAME NetStunts)
endif()
target_sources(restunts PRIVATE ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/online.c
    ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/online_race.c
    ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/online_bots.c
    ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/online_rivals.c
    ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/online_route.c
    ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/online_hud.c)
target_link_libraries(restunts PRIVATE restunts_lobby)
# The dump tools share main.c and the game library, but never go online.
target_compile_definitions(restunts PRIVATE RESTUNTS_ONLINE)
target_sources(restunts_game PRIVATE ${CMAKE_SOURCE_DIR}/src/restunts/c/online_state.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/frame/frame_online_names.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/frame/frame_online_status.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/menu/menu_online_sign.c)
target_compile_definitions(restunts_game PRIVATE RESTUNTS_ONLINE)
install(FILES ${enet_directory}/LICENSE
    DESTINATION share/licenses/restunts RENAME ENet-LICENSE COMPONENT Runtime)
install(FILES ${imgui_directory}/LICENSE.txt
    DESTINATION share/licenses/restunts RENAME ImGui-LICENSE COMPONENT Runtime)

if(RESTUNTS_BUILD_NET_TESTS)
    add_executable(test-net ${net_directory}/tests/test-net.cpp)
    target_link_libraries(test-net PRIVATE restunts_net)
    target_compile_options(test-net PRIVATE -fsigned-char -Wall -Wextra)
    set_target_properties(test-net PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)
    enable_testing()
    add_test(NAME net COMMAND test-net)
endif()
