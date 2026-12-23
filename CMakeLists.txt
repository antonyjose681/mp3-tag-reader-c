cmake_minimum_required(VERSION 3.14)
project(mp3_tag_reader VERSION 2.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(mp3_tag_reader
    src/main.c
    src/id3.c
    src/view.c
    src/edit.c
)

target_include_directories(mp3_tag_reader PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(MSVC)
    target_compile_options(mp3_tag_reader PRIVATE /W4 /WX /D_CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(mp3_tag_reader PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(WIN32)
    target_link_libraries(mp3_tag_reader PRIVATE shell32)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(
            NAME mp3_tag_reader_e2e
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tests.py $<TARGET_FILE:mp3_tag_reader>
        )
    endif()
endif()

install(TARGETS mp3_tag_reader RUNTIME DESTINATION bin)
