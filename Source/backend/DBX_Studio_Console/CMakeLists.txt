cmake_minimum_required(VERSION 3.16)
project(DBX_Studio_Console LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(dbx_studio
    main.cpp
    Database.cpp
    Storage.cpp
    Algorithms.cpp
    DataStructures.cpp
    Benchmark.cpp
)
