cmake_minimum_required(VERSION 3.24)
project(obs-coe-multistream VERSION 1.3.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

add_library(obs-coe-multistream MODULE
  src/plugin-main.cpp
  src/multistream-manager.hpp
  src/multistream-manager.cpp
  src/multistream-dock.hpp
  src/multistream-dock.cpp
  src/plugin-updater.hpp
  src/plugin-updater.cpp
  src/coe-studio-client.hpp
  src/coe-studio-client.cpp
  src/coe-audio-panel.hpp
  src/coe-audio-panel.cpp
  src/coe-scenes-panel.hpp
  src/coe-scenes-panel.cpp
)

set_target_properties(obs-coe-multistream PROPERTIES
  PREFIX ""
  OUTPUT_NAME "obs-coe-multistream"
)

if(DEFINED OBS_SDK_INCLUDE_DIRS AND DEFINED OBS_LIB_FILE AND DEFINED OBS_FRONTEND_LIB_FILE)
  target_include_directories(obs-coe-multistream PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OBS_SDK_INCLUDE_DIRS}
  )
  target_link_libraries(obs-coe-multistream PRIVATE
    "${OBS_LIB_FILE}"
    "${OBS_FRONTEND_LIB_FILE}"
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
  )
else()
  find_package(libobs REQUIRED)
  find_package(obs-frontend-api REQUIRED)
  target_include_directories(obs-coe-multistream PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OBS_WEBSOCKET_INCLUDE_DIR}
  )
  target_link_libraries(obs-coe-multistream PRIVATE
    OBS::libobs
    OBS::obs-frontend-api
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
  )
endif()

if(WIN32)
  target_link_libraries(obs-coe-multistream PRIVATE winhttp)
endif()

if(MSVC)
  target_compile_definitions(obs-coe-multistream PRIVATE
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    HAVE_OBSCONFIG_H
  )
  target_compile_options(obs-coe-multistream PRIVATE /W4 /EHsc)
endif()
