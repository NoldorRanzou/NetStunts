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
    ${net_directory}/net_protocol.cpp ${net_directory}/net_session.cpp)
target_link_libraries(restunts_net PUBLIC restunts_enet)
target_compile_options(restunts_net PRIVATE -fsigned-char -Wall -Wextra)
set_target_properties(restunts_net PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)

target_link_libraries(restunts PRIVATE restunts_net)
# The dump tools share main.c and the game library, but never go online.
target_compile_definitions(restunts PRIVATE RESTUNTS_ONLINE)
target_compile_definitions(restunts_game PRIVATE RESTUNTS_ONLINE)
install(FILES ${enet_directory}/LICENSE
    DESTINATION share/licenses/restunts RENAME ENet-LICENSE COMPONENT Runtime)

if(RESTUNTS_BUILD_NET_TESTS)
    add_executable(test-net ${net_directory}/tests/test-net.cpp)
    target_link_libraries(test-net PRIVATE restunts_net)
    target_compile_options(test-net PRIVATE -fsigned-char -Wall -Wextra)
    set_target_properties(test-net PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)
    enable_testing()
    add_test(NAME net COMMAND test-net)
endif()
