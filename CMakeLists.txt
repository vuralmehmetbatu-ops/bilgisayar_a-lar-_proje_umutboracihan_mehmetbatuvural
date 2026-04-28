cmake_minimum_required(VERSION 3.16)
project(BIL314FileShare LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(include)

find_package(Curses REQUIRED)
include_directories(${CURSES_INCLUDE_DIR})

add_executable(fileshare_server src/server.cpp)
add_executable(fileshare_client src/client.cpp)
add_executable(fileshare_menu_client src/client_menu.cpp)
add_executable(fileshare_web_server src/web_server.cpp)
target_link_libraries(fileshare_menu_client ${CURSES_LIBRARIES})
