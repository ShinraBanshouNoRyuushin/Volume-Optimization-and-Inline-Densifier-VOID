cmake_minimum_required(VERSION 3.24)
project(VOID VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /WX /utf-8 /permissive- /EHsc)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    add_compile_options(-Wall -Wextra -Werror)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

add_executable(VOID WIN32
    src/main.cpp
    res/void.rc
    res/void.manifest
)
target_include_directories(VOID PRIVATE src)
target_link_libraries(VOID PRIVATE
    comctl32
    dwmapi
    gdiplus
    msimg32
    ole32
    shell32
    uxtheme
    gdi32
    user32
    advapi32
)

add_executable(void_tests
    tests/void_tests.cpp
)
target_include_directories(void_tests PRIVATE src)
target_link_libraries(void_tests PRIVATE
    shell32
    gdi32
    user32
    advapi32
)
