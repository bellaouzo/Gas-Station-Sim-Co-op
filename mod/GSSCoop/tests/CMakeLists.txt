# Off-game unit tests: core/ and net/ only (no UE4SS). Build+run: .\scripts\build.ps1 -Tests
cmake_minimum_required(VERSION 3.22)
project(GSSCoopTests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GSS_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../src")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../external/enet" "${CMAKE_BINARY_DIR}/enet" EXCLUDE_FROM_ALL)

add_executable(GSSCoopTests
    TestMain.cpp
    test_bytes.cpp
    test_protocol.cpp
    test_interpolator.cpp
    test_session.cpp
    test_enet.cpp
    "${GSS_SRC}/core/Bytes.cpp"
    "${GSS_SRC}/core/Protocol.cpp"
    "${GSS_SRC}/core/Session.cpp"
    "${GSS_SRC}/core/Interpolator.cpp"
    "${GSS_SRC}/net/EnetTransport.cpp"
)
target_include_directories(GSSCoopTests PRIVATE "${GSS_SRC}" "${GSS_SRC}/../../../external/enet/include")
target_link_libraries(GSSCoopTests PRIVATE enet)
if(MSVC)
    target_compile_options(GSSCoopTests PRIVATE /W4 /permissive- /utf-8)
endif()
