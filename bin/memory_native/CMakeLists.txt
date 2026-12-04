find_package(SQLite3 REQUIRED)
if(TARGET SQLite3::SQLite3)
    set(MEMORY_SQLITE_TARGET SQLite3::SQLite3)
else()
    set(MEMORY_SQLITE_TARGET SQLite::SQLite3)
endif()
# New Protobuf releases export transitive Abseil dependencies in their config.
# Debian 13's older Protobuf also works with CMake's module finder.
find_package(Protobuf CONFIG QUIET)
if(NOT Protobuf_FOUND)
    find_package(Protobuf REQUIRED)
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(MEMORY_PROTO ${PROJECT_SOURCE_DIR}/bin/memory_management/src/main/proto/memory_protocol.proto)
protobuf_generate(LANGUAGE cpp APPEND_PATH OUT_VAR MEMORY_PROTO_SOURCES PROTOS ${MEMORY_PROTO})
add_executable(gxde-ai-mem-mgr
    main.cpp database.cpp protocol.cpp
    ${MEMORY_PROTO_SOURCES})
target_include_directories(gxde-ai-mem-mgr PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(gxde-ai-mem-mgr PRIVATE Qt6::Core Qt6::Network ${MEMORY_SQLITE_TARGET} protobuf::libprotobuf)
# The app and memory executable are built and installed together, on every architecture.
set_target_properties(gxde-ai-mem-mgr PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
add_custom_command(TARGET gxde-ai-mem-mgr POST_BUILD
    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/memory/native.py $<TARGET_FILE:gxde-ai-mem-mgr>
    COMMENT "Verifying required native memory backend"
    VERBATIM)
add_test(NAME memory-native
    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/memory/native.py $<TARGET_FILE:gxde-ai-mem-mgr>)
install(TARGETS gxde-ai-mem-mgr RUNTIME DESTINATION bin)
install(FILES NOTICE.md ${PROJECT_SOURCE_DIR}/LICENSE
    ${PROJECT_SOURCE_DIR}/bin/memory_management/licenses/protobuf-LICENSE
    DESTINATION share/doc/gxde-ai-see/memory)
