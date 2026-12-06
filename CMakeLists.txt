cmake_minimum_required(VERSION 3.16)
project(ClaireAndAlexCityOutbreak LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(RAYLIB_PATH "C:/raylib/raylib" CACHE PATH "Path to raylib source/install")

add_executable(ClaireAndAlex WIN32 src/main.c)
target_include_directories(ClaireAndAlex PRIVATE "${RAYLIB_PATH}/src")
target_compile_definitions(ClaireAndAlex PRIVATE PLATFORM_DESKTOP)
target_link_directories(ClaireAndAlex PRIVATE "${RAYLIB_PATH}/src")
target_link_libraries(ClaireAndAlex PRIVATE raylib opengl32 gdi32 winmm shcore)

if(MINGW)
    target_link_options(ClaireAndAlex PRIVATE -static)
    target_compile_options(ClaireAndAlex PRIVATE -Wall -Wshadow -Wunused-parameter)
endif()
