cmake_minimum_required(VERSION 3.22)

if(NOT "${METAMODULE_SDK_DIR}" STREQUAL "")
	message("METAMODULE_SDK_DIR set by CMake variable ${METAMODULE_SDK_DIR}")
elseif (DEFINED ENV{METAMODULE_SDK_DIR})
	set(METAMODULE_SDK_DIR "$ENV{METAMODULE_SDK_DIR}")
	message("METAMODULE_SDK_DIR set by environment variable ${METAMODULE_SDK_DIR}")
else()
	set(METAMODULE_SDK_DIR "${CMAKE_CURRENT_LIST_DIR}/../metamodule-plugin-sdk")
	message("METAMODULE_SDK_DIR set to default: ${METAMODULE_SDK_DIR}")
endif()

include(${METAMODULE_SDK_DIR}/plugin.cmake)

project(SineStar VERSION 2.2.0 DESCRIPTION "Sine Star for MetaModule" LANGUAGES C CXX ASM)

add_library(SineStar STATIC)

set(SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)

target_sources(SineStar PRIVATE
	${SOURCE_DIR}/src/plugin.cpp
	${SOURCE_DIR}/src/Swarm.cpp
	${SOURCE_DIR}/src/Quartet.cpp)

target_include_directories(SineStar PRIVATE ${SOURCE_DIR}/src)
target_compile_options(SineStar PRIVATE -O3 -ffast-math)

if(NOT DEFINED INSTALL_DIR)
	set(INSTALL_DIR ${CMAKE_CURRENT_LIST_DIR}/metamodule-plugins)
endif()

create_plugin(
	SOURCE_LIB      SineStar
	PLUGIN_NAME     SineStar
	PLUGIN_JSON     ${SOURCE_DIR}/plugin.json
	SOURCE_ASSETS   ${CMAKE_CURRENT_LIST_DIR}/assets
	DESTINATION     ${INSTALL_DIR}
)
