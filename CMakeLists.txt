cmake_minimum_required(VERSION 3.20)

project(ai_assistant LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- Куда класть артефакты ---
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# --- MSVC: UTF-8 для исходников + макросы ---
if(MSVC)
    add_compile_options(/utf-8 /W3)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# --- Зависимости ---
include(cmake/Dependencies.cmake)

# --- Ядро ассистента ---
add_library(assistant_core STATIC
    src/Session.cpp
    src/llm/LlmEngine.cpp
    src/agent/ToolRegistry.cpp
    src/agent/AgentLoop.cpp
    src/agent/IntentRouter.cpp
    src/tools/AppCatalog.cpp
    src/window/WindowManager.cpp
    src/window/NotepadSave.cpp
    src/window/Calculator.cpp
    src/voice/VoiceInput.cpp
)
target_include_directories(assistant_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(assistant_core PUBLIC
    llama
    sqlite3
    nlohmann_json::nlohmann_json
)

# --- Точка входа ---
# Link registrars directly so the static library linker cannot discard them.
file(GLOB TOOL_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tools/*Tool.cpp")
add_executable(ai_assistant src/main.cpp ${TOOL_SOURCES})
add_executable(assistant_gui WIN32 src/ui/Desktop.cpp ${TOOL_SOURCES})
target_compile_definitions(assistant_gui PRIVATE UNICODE _UNICODE)
target_link_libraries(assistant_gui PRIVATE assistant_core comctl32 gdi32)
target_link_libraries(ai_assistant PRIVATE assistant_core)

# --- WinAPI-библиотеки (после add_executable!) ---
if(WIN32)
    target_link_libraries(assistant_core PUBLIC winmm shell32 user32 shlwapi advapi32 uuid ole32 oleaut32)
endif()

# --- Копируем config/ рядом с exe ---
add_custom_command(TARGET ai_assistant POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/config
        $<TARGET_FILE_DIR:ai_assistant>/config
    COMMENT "Copying config/ to output directory"
)
