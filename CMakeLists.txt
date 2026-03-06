cmake_minimum_required(VERSION 3.10)
project(agent C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Options
option(AGENT_PLATFORM_LINUX "Build for Linux" ON)
option(AGENT_BUILD_TESTS "Build tests" ON)

if(AGENT_PLATFORM_LINUX)
    add_definitions(-DAGENT_PLATFORM_LINUX=1 -DAGENT_PLATFORM_NUTTX=0)
else()
    add_definitions(-DAGENT_PLATFORM_LINUX=0 -DAGENT_PLATFORM_NUTTX=1)
endif()

# Sources
set(AGENT_SOURCES
    src/agent_core.c
    src/agent_llm.c
    src/agent_tools.c
    src/agent_memory.c
    src/agent_skills.c
    src/agent_queue.c
    src/agent_conv.c
    src/agent_timer.c
)

# Headers
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/cJSON
)

# cJSON
add_library(cjson STATIC cJSON/cJSON.c)
target_include_directories(cjson PUBLIC ${CMAKE_SOURCE_DIR}/cJSON)

# Agent library
add_library(agent STATIC ${AGENT_SOURCES})
target_link_libraries(agent cjson pthread)
target_include_directories(agent PUBLIC ${CMAKE_SOURCE_DIR}/include)

# Command line tool
add_executable(agent_bin src/agent_cmd.c)
set_target_properties(agent_bin PROPERTIES OUTPUT_NAME agent)
target_link_libraries(agent_bin agent cjson pthread curl)

# Tests
if(AGENT_BUILD_TESTS)
    enable_testing()

    add_executable(test_queue tests/test_queue.c)
    target_link_libraries(test_queue agent cjson pthread)
    add_test(NAME test_queue COMMAND test_queue)

    add_executable(test_conv tests/test_conv.c)
    target_link_libraries(test_conv agent cjson pthread)
    add_test(NAME test_conv COMMAND test_conv)

    add_executable(test_timer tests/test_timer.c)
    target_link_libraries(test_timer agent cjson pthread)
    add_test(NAME test_timer COMMAND test_timer)

    add_executable(test_skills tests/test_skills.c)
    target_link_libraries(test_skills agent cjson pthread)
    add_test(NAME test_skills COMMAND test_skills)

    add_executable(test_llm tests/test_llm.c)
    target_link_libraries(test_llm agent cjson pthread)
    add_test(NAME test_llm COMMAND test_llm)

    add_executable(test_tools tests/test_tools.c)
    target_link_libraries(test_tools agent cjson pthread)
    add_test(NAME test_tools COMMAND test_tools)

    add_executable(test_core tests/test_core.c)
    target_link_libraries(test_core agent cjson pthread)
    add_test(NAME test_core COMMAND test_core)
endif()

# Install
install(TARGETS agent ARCHIVE DESTINATION lib)
install(TARGETS agent_bin RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include/agent)
