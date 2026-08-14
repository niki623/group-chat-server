cmake_minimum_required(VERSION 3.10)
project(assignment11)

add_executable(server src/server.c)
add_executable(client src/client.c)

target_link_libraries(server pthread)
target_link_libraries(client pthread)
