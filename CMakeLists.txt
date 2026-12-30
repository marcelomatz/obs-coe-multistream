cmake_minimum_required(VERSION 3.24)
project(obs-coe-multistream VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(obs-coe-multistream MODULE
  src/plugin-main.cpp
  src/multistream-manager.hpp
  src/multistream-manager.cpp
)

set_target_properties(obs-coe-multistream PROPERTIES
  PREFIX ""
  OUTPUT_NAME "obs-coe-multistream"
)

if(DEFINED OBS_SDK_INCLUDE_DIRS AND DEFINED OBS_LIB_FILE AND DEFINED OBS_FRONTEND_LIB_FILE)
  # Modo CI rápido: headers oficiais do OBS Studio + import libs (.lib) geradas da release oficial
  target_include_directories(obs-coe-multistream PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OBS_SDK_INCLUDE_DIRS}
  )
  target_link_libraries(obs-coe-multistream PRIVATE
    "${OBS_LIB_FILE}"
    "${OBS_FRONTEND_LIB_FILE}"
  )
else()
  # Modo SDK completo (obs-plugintemplate / CMake find_package)
  find_package(libobs REQUIRED)
  find_package(obs-frontend-api REQUIRED)
  target_include_directories(obs-coe-multistream PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OBS_WEBSOCKET_INCLUDE_DIR}
  )
  target_link_libraries(obs-coe-multistream PRIVATE
    OBS::libobs
    OBS::obs-frontend-api
  )
endif()

if(MSVC)
  target_compile_definitions(obs-coe-multistream PRIVATE
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    HAVE_OBSCONFIG_H
  )
  target_compile_options(obs-coe-multistream PRIVATE /W4 /EHsc)
endif()
