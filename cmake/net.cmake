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

# The automatic updates look for the packages of this version or a later one in
# the releases of a repository of GitHub. Without it, there are no updates.
set(NETSTUNTS_VERSION 1.0.3)
set(NETSTUNTS_REPOSITORY "" CACHE STRING "Owner and name of the repository with the releases")
set(NETSTUNTS_UPDATE_TEST "" CACHE STRING "Address that replaces GitHub in a test of the updates")
mark_as_advanced(NETSTUNTS_UPDATE_TEST)

# Windows takes the icon from the program, also for its window. Other systems
# load the picture. tools/make_icon.ps1 draws both.
set(NETSTUNTS_ICON "${CMAKE_SOURCE_DIR}/assets/icon/netstunts.ico")
if(WIN32)
    enable_language(RC)
    # Windows wants four numbers.
    string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+" NETSTUNTS_NUMBERS
        "${NETSTUNTS_VERSION}.0.0.0")
    string(REPLACE "." "," NETSTUNTS_NUMBERS "${NETSTUNTS_NUMBERS}")
endif()
function(netstunts_describe target program_description)
    if(WIN32)
        set(resource "${CMAKE_BINARY_DIR}/generated/${target}.rc")
        configure_file("${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3/netstunts.rc.in"
            "${resource}" @ONLY)
        set_property(SOURCE "${resource}" APPEND PROPERTY OBJECT_DEPENDS "${NETSTUNTS_ICON}")
        target_sources(${target} PRIVATE "${resource}")
    endif()
endfunction()

set(net_directory "${CMAKE_SOURCE_DIR}/src/net")
add_library(restunts_net STATIC ${net_directory}/NetStunts.cpp ${net_directory}/net_options.cpp
    ${net_directory}/net_announcer.cpp ${net_directory}/net_bans.cpp
    ${net_directory}/net_browser.cpp ${net_directory}/net_cars.cpp
    ${net_directory}/net_commands.cpp
    ${net_directory}/net_console.cpp ${net_directory}/net_events.cpp
    ${net_directory}/net_files.cpp ${net_directory}/net_gaps.cpp
    ${net_directory}/net_master.cpp
    ${net_directory}/net_motion.cpp
    ${net_directory}/net_protocol.cpp ${net_directory}/net_recording.cpp
    ${net_directory}/net_release.cpp
    ${net_directory}/net_rooms.cpp ${net_directory}/net_update.cpp
    ${net_directory}/net_upnp.cpp
    ${net_directory}/net_room.cpp ${net_directory}/net_session.cpp
    ${net_directory}/net_session_host.cpp ${net_directory}/net_session_replay.cpp
    ${net_directory}/net_settings.cpp ${net_directory}/net_transfer.cpp
    ${net_directory}/net_votes.cpp)
find_package(Threads REQUIRED)
target_link_libraries(restunts_net PUBLIC restunts_enet Threads::Threads)
target_compile_definitions(restunts_net PRIVATE NETSTUNTS_VERSION="${NETSTUNTS_VERSION}"
    NETSTUNTS_WIDE_VERSION=L"${NETSTUNTS_VERSION}"
    NETSTUNTS_REPOSITORY="${NETSTUNTS_REPOSITORY}")
if(NETSTUNTS_UPDATE_TEST)
    target_compile_definitions(restunts_net PRIVATE
        NETSTUNTS_UPDATE_TEST="${NETSTUNTS_UPDATE_TEST}")
endif()
if(WIN32)
    target_link_libraries(restunts_net PUBLIC winhttp bcrypt)
endif()
target_compile_options(restunts_net PRIVATE -fsigned-char -Wall -Wextra)
set_target_properties(restunts_net PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)

add_executable(restunts_master ${CMAKE_SOURCE_DIR}/src/master/main.cpp)
target_link_libraries(restunts_master PRIVATE restunts_net)
target_compile_options(restunts_master PRIVATE -fsigned-char -Wall -Wextra)
set_target_properties(restunts_master PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON
    OUTPUT_NAME NetStunts-Master)
if(MINGW)
    target_link_options(restunts_master PRIVATE -static)
endif()
netstunts_describe(restunts_master "NetStunts, list of rooms")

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
add_library(restunts_lobby STATIC ${net_directory}/net_lobby.cpp ${net_directory}/net_menu.cpp
    ${net_directory}/net_player_text.cpp ${net_directory}/net_screen.cpp
    ${net_directory}/net_table.cpp)
target_link_libraries(restunts_lobby PUBLIC restunts_imgui restunts_net)
target_compile_options(restunts_lobby PRIVATE -fsigned-char -Wall -Wextra)
set_target_properties(restunts_imgui restunts_lobby PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)

set_target_properties(restunts PROPERTIES OUTPUT_NAME NetStunts)
set(online_directory ${CMAKE_SOURCE_DIR}/src/restunts/platform/sdl3)
target_sources(restunts PRIVATE ${online_directory}/online.c ${online_directory}/online_bots.c
    ${online_directory}/online_chat.c ${online_directory}/online_colors.c
    ${online_directory}/online_data.c ${online_directory}/online_map.c
    ${online_directory}/online_director.c
    ${online_directory}/online_hud.c ${online_directory}/online_race.c
    ${online_directory}/online_rivals.c ${online_directory}/online_route.c
    ${online_directory}/online_server.c)
target_link_libraries(restunts PRIVATE restunts_lobby)
# The title of the window has the version, with a room and without it.
set_property(SOURCE ${online_directory}/video.c ${online_directory}/online.c APPEND PROPERTY
    COMPILE_DEFINITIONS "SDL3_WINDOW_TITLE=\"NetStunts ${NETSTUNTS_VERSION}\"")
# The dump tools share main.c and the game library, but never go online.
target_compile_definitions(restunts PRIVATE RESTUNTS_ONLINE)

# The dedicated server is the same program, which opens a room on its own.
get_target_property(restunts_sources restunts SOURCES)
get_target_property(restunts_definitions restunts COMPILE_DEFINITIONS)
add_executable(restunts_server ${restunts_sources})
target_compile_definitions(restunts_server PRIVATE ${restunts_definitions} RESTUNTS_SERVER)
target_link_libraries(restunts_server PRIVATE restunts_game restunts_lobby)
set_target_properties(restunts_server PROPERTIES OUTPUT_NAME NetStunts-Server)
netstunts_describe(restunts "NetStunts")
netstunts_describe(restunts_server "NetStunts, dedicated server")
if(NOT WIN32)
    install(FILES "${CMAKE_SOURCE_DIR}/assets/icon/netstunts.png"
        DESTINATION bin/icon COMPONENT Runtime)
endif()
install(TARGETS restunts_server restunts_master RUNTIME DESTINATION bin COMPONENT Runtime)

target_sources(restunts_game PRIVATE ${CMAKE_SOURCE_DIR}/src/restunts/c/online_state.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/frame/frame_online_names.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/frame/frame_online_map.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/frame/frame_online_status.c
    ${CMAKE_SOURCE_DIR}/src/restunts/c/menu/menu_online_sign.c)
target_compile_definitions(restunts_game PRIVATE RESTUNTS_ONLINE)
install(FILES ${enet_directory}/LICENSE
    DESTINATION share/licenses/restunts RENAME ENet-LICENSE COMPONENT Runtime)
install(FILES ${imgui_directory}/LICENSE.txt
    DESTINATION share/licenses/restunts RENAME ImGui-LICENSE COMPONENT Runtime)

if(RESTUNTS_BUILD_NET_TESTS)
    add_executable(test-net ${net_directory}/tests/test-net.cpp
        ${net_directory}/tests/test-net-host.cpp ${net_directory}/tests/test-net-rooms.cpp
        ${net_directory}/tests/test-net-recording.cpp)
    target_link_libraries(test-net PRIVATE restunts_net)
    target_compile_options(test-net PRIVATE -fsigned-char -Wall -Wextra)
    set_target_properties(test-net PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)
    enable_testing()
    add_test(NAME net COMMAND test-net)
endif()
