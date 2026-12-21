#llama.cpp
set(GGML_CUDA ON CACHE BOOL "" FORCE)
set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)

add_subdirectory(${CMAKE_SOURCE_DIR}/third_party/llama.cpp
                 ${CMAKE_BINARY_DIR}/_deps/llama.cpp
                 EXCLUDE_FROM_ALL)

if(MSVC)
    target_compile_options(llama PRIVATE /Zc:char8_t-)
endif()

#sqlite
add_library(sqlite3 STATIC
            ${CMAKE_SOURCE_DIR}/third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3 PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/sqlite
)

#nlohmann/json
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE
    ${CMAKE_SOURCE_DIR}/third_party/nlohmann_json
)
add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)

#stb
add_library(stb INTERFACE)
target_include_directories(stb INTERFACE
    ${CMAKE_SOURCE_DIR}/third_party/stb
)