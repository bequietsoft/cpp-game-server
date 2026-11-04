cmake_minimum_required(VERSION 3.16)
project(game_server CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # 

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

include(${CMAKE_BINARY_DIR}/conanbuildinfo_multi.cmake)
conan_basic_setup(TARGETS)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# Модель игры (статическая библиотека)
add_library(game_model STATIC src/app/game/game.cpp)
target_include_directories(game_model PUBLIC ${CMAKE_SOURCE_DIR}/src/app/game)
target_link_libraries(game_model PRIVATE CONAN_PKG::boost)

# Репозиторий (статическая библиотека)
add_library(repo STATIC src/repo/repo.cpp)
target_include_directories(repo PUBLIC ${CMAKE_SOURCE_DIR}/src/repo)
target_link_libraries(repo PUBLIC CONAN_PKG::libpqxx)

# Игровой сервер
add_executable(game_server src/main.cpp	src/http_server.cpp)
target_link_libraries(game_server PRIVATE CONAN_PKG::boost)
target_link_libraries(game_server PRIVATE Threads::Threads)
target_link_libraries(game_server PRIVATE game_model)
target_link_libraries(game_server PRIVATE repo)

# Тесты
add_executable(game_server_tests 
    tests/model_tests.cpp 
    tests/loot_generator_tests.cpp
    tests/collision_detector_tests.cpp
)
target_link_libraries(game_server_tests PRIVATE	CONAN_PKG::catch2 game_model)

# # Флаги компиляции и опции линковки
# target_compile_options(game_server PRIVATE $<$<CXX_COMPILER_ID:GNU>:-pthread>)
# target_link_options(game_server PRIVATE $<$<CXX_COMPILER_ID:GNU>:-pthread>)
