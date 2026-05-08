cmake_minimum_required(VERSION 3.16)
project(BIL314FileShare LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

## Removed CLI/TUI and TCP server targets to avoid accidental execution during demos.
## Only the web server target is built by default now.
add_executable(fileshare_web_server src/web_server.cpp)
target_include_directories(fileshare_web_server PRIVATE include)

find_package(CURL REQUIRED)
target_link_libraries(fileshare_web_server PRIVATE CURL::libcurl)
