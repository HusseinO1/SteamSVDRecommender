cmake_minimum_required(VERSION 3.16)
project(SteamSVDJsonRecommender LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

# Eigen (header-only): use an installed copy if there is one, otherwise download 3.4.0
find_package(Eigen3 3.4 QUIET NO_MODULE)
if(NOT TARGET Eigen3::Eigen)
    include(FetchContent)
    if(POLICY CMP0169)
        cmake_policy(SET CMP0169 OLD)  # allow FetchContent_Populate on CMake >= 3.30
    endif()
    FetchContent_Declare(
        eigen3
        GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
        GIT_TAG 3.4.0
        GIT_SHALLOW TRUE
    )
    FetchContent_GetProperties(eigen3)
    if(NOT eigen3_POPULATED)
        FetchContent_Populate(eigen3)
    endif()
    add_library(Eigen3::Eigen INTERFACE IMPORTED)
    target_include_directories(Eigen3::Eigen INTERFACE "${eigen3_SOURCE_DIR}")
endif()

add_executable(SteamSVDJsonRecommender
    src/main.cpp
    src/SteamRecommender.h
    src/SteamRecommender.cpp
    src/galaxyview.h
    src/galaxyview.cpp
    src/Vizdata.h
)

if(MINGW)
    target_compile_options(SteamSVDJsonRecommender PRIVATE -Wa,-mbig-obj -O2)
elseif(MSVC)
    target_compile_options(SteamSVDJsonRecommender PRIVATE /bigobj)
endif()

target_link_libraries(SteamSVDJsonRecommender PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Eigen3::Eigen
)

# Put the catalog next to the executable so the app finds it on start-up
set(CATALOG_JSON "${CMAKE_CURRENT_SOURCE_DIR}/data/games.json")
if(EXISTS "${CATALOG_JSON}")
    add_custom_command(TARGET SteamSVDJsonRecommender POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CATALOG_JSON}" "$<TARGET_FILE_DIR:SteamSVDJsonRecommender>/games.json")
endif()
