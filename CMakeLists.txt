cmake_minimum_required(VERSION 3.10)
project(socket_learning LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Enable POSIX extensions (accept4, SOCK_NONBLOCK, etc.)
add_compile_definitions(_GNU_SOURCE)

# Warnings + debug symbols
add_compile_options(-Wall -Wextra -g)

# pthread
find_package(Threads REQUIRED)

# Glob all .c files in src/
file(GLOB SOURCES "src/*.c")

foreach(src ${SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE Threads::Threads)
endforeach()
