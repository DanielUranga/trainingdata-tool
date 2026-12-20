cmake_minimum_required (VERSION 3.12)
project(trainingdata-tool C CXX)

file(GLOB_RECURSE sources src/*.cpp src/*.h)

# Path to an lc0 0.33 source tree (the lc0 submodule once it is moved to 0.33).
set(LC0_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lc0" CACHE PATH "Path to the lc0 0.33 source tree")

# lc0 generates proto/net.pb.h from net.proto with a Python script. The proto
# file lives in the libs/lczero-common submodule in 0.32 and in proto/ in 0.33.
if (EXISTS "${LC0_DIR}/libs/lczero-common/proto/net.proto")
    set(LC0_PROTO_ROOT "${LC0_DIR}/libs/lczero-common")
else()
    set(LC0_PROTO_ROOT "${LC0_DIR}")
endif()
if (NOT EXISTS "${LC0_PROTO_ROOT}/proto/net.proto")
    message(FATAL_ERROR "net.proto not found. Run: git submodule update --init --recursive")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(LC0_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/lc0_gen")
set(LC0_NET_PB_H "${LC0_GEN_DIR}/proto/net.pb.h")
add_custom_command(
    OUTPUT "${LC0_NET_PB_H}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LC0_GEN_DIR}"
    COMMAND ${Python3_EXECUTABLE} "${LC0_DIR}/scripts/compile_proto.py"
            "--proto_path=${LC0_PROTO_ROOT}" "--cpp_out=${LC0_GEN_DIR}" proto/net.proto
    WORKING_DIRECTORY "${LC0_PROTO_ROOT}"
    DEPENDS "${LC0_PROTO_ROOT}/proto/net.proto" "${LC0_DIR}/scripts/compile_proto.py"
    VERBATIM
)

# Only the lc0 files the tool needs: board, position and encoder, plus the
# logging and protobuf helpers they include.
add_library(lc0_core STATIC
    "${LC0_DIR}/src/chess/board.cc"
    "${LC0_DIR}/src/chess/position.cc"
    "${LC0_DIR}/src/neural/encoder.cc"
    "${LC0_DIR}/src/utils/logging.cc"
    "${LC0_DIR}/src/utils/protomessage.cc"
    "${LC0_NET_PB_H}"
)
target_include_directories(lc0_core PUBLIC "${LC0_DIR}/src" "${LC0_GEN_DIR}")
# lc0 includes <absl/cleanup/cleanup.h>; compat/ holds a minimal replacement.
target_include_directories(lc0_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/compat")
set_target_properties(lc0_core PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

AUX_SOURCE_DIRECTORY(polyglot/src polyglot)
AUX_SOURCE_DIRECTORY(zlib zlib)

find_package(Boost 1.65.0)

add_executable(trainingdata-tool ${sources} ${polyglot} ${zlib})

# polyglot/src comes before the lc0 include path so that "pgn.h" resolves to
# polyglot's header, not lc0's chess/pgn.h.
target_include_directories(trainingdata-tool PRIVATE
    "polyglot/src"
    "zlib"
    ${Boost_INCLUDE_DIRS}
)
target_link_libraries(trainingdata-tool PRIVATE lc0_core)
if (UNIX)
    target_link_libraries(trainingdata-tool PRIVATE -lpthread -lstdc++fs)
endif(UNIX)

set_target_properties(trainingdata-tool PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS ON
)

add_compile_definitions(NO_PEXT)
