# verdite_online: the rooms co-op plays in (third_party/verdite-online), over libdatachannel with Mbed TLS, both built
# here from their submodules so that a player's computer needs nothing installed. Without the submodules there is no
# target, and the game is built without co-op.
set(KF4_DATACHANNEL ${CMAKE_SOURCE_DIR}/third_party/libdatachannel)
set(KF4_MBEDTLS ${CMAKE_SOURCE_DIR}/third_party/mbedtls)
if(NOT EXISTS ${KF4_DATACHANNEL}/deps/libjuice/CMakeLists.txt OR NOT EXISTS ${KF4_DATACHANNEL}/deps/usrsctp/CMakeLists.txt
   OR NOT EXISTS ${KF4_DATACHANNEL}/deps/plog/include OR NOT EXISTS ${KF4_MBEDTLS}/library/error.c)
    message(STATUS "co-op: left out (git submodule update --init, then .github/submodules.sh's last lines)")
    return()
endif()
enable_language(CXX)

# Mbed TLS as one library of our own: its CMake wants Python and its framework submodule. The DTLS key export and
# SRTP profiles libdatachannel names need MBEDTLS_SSL_DTLS_SRTP; threads: its connections run on several.
file(GLOB KF4_MBEDTLS_FILES CONFIGURE_DEPENDS third_party/mbedtls/library/*.c)
add_library(kf4_mbedtls STATIC EXCLUDE_FROM_ALL ${KF4_MBEDTLS_FILES})
target_include_directories(kf4_mbedtls SYSTEM PUBLIC ${KF4_MBEDTLS}/include PRIVATE ${KF4_MBEDTLS}/library)
target_compile_definitions(kf4_mbedtls PUBLIC MBEDTLS_USER_CONFIG_FILE="${CMAKE_SOURCE_DIR}/cmake/mbedtls_config.h")
target_compile_options(kf4_mbedtls PRIVATE -w)
find_package(Threads REQUIRED)
target_link_libraries(kf4_mbedtls PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(kf4_mbedtls PUBLIC bcrypt ws2_32)
endif()
# (imported: libdatachannel exports itself for installing, which a plain target of ours would stop)
add_library(MbedTLS::MbedTLS INTERFACE IMPORTED GLOBAL)
set_target_properties(MbedTLS::MbedTLS PROPERTIES INTERFACE_LINK_LIBRARIES kf4_mbedtls)

function(kf4_add_libdatachannel)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    set(CMAKE_POLICY_DEFAULT_CMP0069 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_SHARED_DEPS_LIBS OFF)
    set(USE_MBEDTLS ON)
    set(NO_EXAMPLES ON)
    set(NO_TESTS ON)
    set(NO_MEDIA ON)
    set(WARNINGS_AS_ERRORS OFF)
    set(sctp_werror OFF)
    add_subdirectory(${KF4_DATACHANNEL} ${CMAKE_BINARY_DIR}/libdatachannel EXCLUDE_FROM_ALL)
endfunction()
kf4_add_libdatachannel()

# libdatachannel turns the check of a service's certificate off on Windows, where OpenSSL finds no certificates by
# itself; Mbed TLS is given them (port/platform/root_certificates.cpp). Its file is built from a copy that checks.
set(KF4_WEBSOCKET ${KF4_DATACHANNEL}/src/impl/websocket.cpp)
set(KF4_WEBSOCKET_CHECKED ${CMAKE_BINARY_DIR}/libdatachannel_edited/websocket.cpp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${KF4_WEBSOCKET})
file(READ ${KF4_WEBSOCKET} text)
string(REPLACE "if (std::exchange(verify, false)) {" "if (false) {" checked "${text}")
if(checked STREQUAL text)
    message(FATAL_ERROR "libdatachannel's websocket.cpp has changed: see that it checks certificates on Windows")
endif()
file(CONFIGURE OUTPUT ${KF4_WEBSOCKET_CHECKED} CONTENT "${checked}" @ONLY)
get_target_property(sources datachannel-static SOURCES)
list(FIND sources ${KF4_WEBSOCKET} at)
if(at EQUAL -1)
    message(FATAL_ERROR "libdatachannel no longer builds src/impl/websocket.cpp")
endif()
list(TRANSFORM sources REPLACE "^.*/src/impl/websocket\\.cpp$" ${KF4_WEBSOCKET_CHECKED})
set_target_properties(datachannel-static PROPERTIES SOURCES "${sources}")
# (its own folder's headers first, as beside them: the library's public ones have some of the same names)
set_source_files_properties(${KF4_WEBSOCKET_CHECKED} TARGET_DIRECTORY datachannel-static
                            PROPERTIES COMPILE_OPTIONS "-iquote;${KF4_DATACHANNEL}/src/impl")

foreach(library datachannel-static juice juice-static usrsctp)
    if(TARGET ${library})
        target_compile_options(${library} PRIVATE -w)
    endif()
endforeach()

set(KF4_VO ${CMAKE_SOURCE_DIR}/third_party/verdite-online)
add_library(verdite_online STATIC ${KF4_VO}/src/handover.cpp ${KF4_VO}/src/session.cpp ${KF4_VO}/src/signaling.cpp
            ${CMAKE_SOURCE_DIR}/third_party/cjson/cJSON.c)
target_include_directories(verdite_online PUBLIC ${KF4_VO}/include
                           PRIVATE ${KF4_VO}/src ${CMAKE_SOURCE_DIR}/third_party/cjson)
target_link_libraries(verdite_online PRIVATE LibDataChannel::LibDataChannelStatic)
set_target_properties(verdite_online PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
target_compile_options(verdite_online PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)

add_executable(verdite_online_test ${KF4_VO}/tests/main.cpp ${KF4_VO}/tests/handover.cpp ${KF4_VO}/tests/signaling.cpp
               ${KF4_VO}/src/handover.cpp ${KF4_VO}/src/signaling.cpp ${CMAKE_SOURCE_DIR}/third_party/cjson/cJSON.c)
add_executable(verdite_online_fuzz_test ${KF4_VO}/tests/fuzz_frames.cpp ${KF4_VO}/src/signaling.cpp
               ${CMAKE_SOURCE_DIR}/third_party/cjson/cJSON.c)
target_compile_definitions(verdite_online_fuzz_test PRIVATE KF4_FUZZ_MAIN)
foreach(test verdite_online_test verdite_online_fuzz_test)
    target_include_directories(${test} PRIVATE ${KF4_VO}/src ${KF4_VO}/tests ${CMAKE_SOURCE_DIR}/third_party/cjson)
    set_target_properties(${test} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    add_test(NAME ${test} COMMAND ${test})
endforeach()
# two sessions through a running service: not a unit test (it needs one)
add_executable(vo_pair EXCLUDE_FROM_ALL ${KF4_VO}/tests/pair.cpp)
target_link_libraries(vo_pair PRIVATE verdite_online)
set_target_properties(vo_pair PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
