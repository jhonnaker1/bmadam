#
# OpenAdam, BMAdam for the desktop (macOS, Windows, Linux) on SDL3:
#
#   cmake -S src/desktop -B build-desktop -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-desktop -j8
#
# With -DOPENADAM_VENDORED_SDL=ON, SDL3 is downloaded and built into the
# program (no SDL3 to install, nothing to ship beside it): for release
# builds.
#
# adamcore, pico9918-core and the port are the Pi's (third_party, src/port);
# host_sdl.c stands in for the Circle kernel. The lists of sources are read
# from the Pi's makefiles, so a file added there is built here too.
#

cmake_minimum_required(VERSION 3.20)
project(OpenAdam C)

get_filename_component(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
file(READ ${ROOT}/VERSION OPENADAM_VERSION)
string(STRIP "${OPENADAM_VERSION}" OPENADAM_VERSION)

option(OPENADAM_VENDORED_SDL "Build SDL3 from source into the program" OFF)
include(FetchContent)
if(OPENADAM_VENDORED_SDL)
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
	set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(SDL3
		URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
		DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
	FetchContent_MakeAvailable(SDL3)
else()
	find_package(SDL3 REQUIRED CONFIG)
endif()

# miniz (MIT): MAME's ROM zips
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(BUILD_NO_STDIO OFF CACHE BOOL "" FORCE)
FetchContent_Declare(miniz
	URL https://github.com/richgel999/miniz/archive/refs/tags/3.1.2.tar.gz
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(miniz)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)

# The .c files that VARIABLE lists in the makefile MK, in the folder DIR.
function(sources_from MK VARIABLE DIR OUT)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${MK})
	file(READ ${MK} text)
	string(REGEX REPLACE "\\\\\n" " " text "${text}")
	string(REGEX MATCH "(^|\n)${VARIABLE} *=([^\n]*)" line "${text}")
	string(REGEX MATCHALL "[A-Za-z0-9_/]+\\.c" files "${line}")
	if(NOT files)
		message(FATAL_ERROR "no ${VARIABLE} in ${MK}")
	endif()
	list(TRANSFORM files PREPEND ${DIR}/)
	set(${OUT} ${files} PARENT_SCOPE)
endfunction()

set(PORT ${ROOT}/src/port)
set(ADAMCORE ${ROOT}/third_party/adamcore)
set(PICO9918 ${ROOT}/third_party/pico9918-core/src)
set(ZLIB ${ROOT}/third_party/zlib)
sources_from(${PORT}/adamcore.mk ADAMCORE_SRCS ${ADAMCORE}/src ADAMCORE_SOURCES)
sources_from(${PORT}/adamcore.mk ADAMCORE_PORT_SRCS ${PORT} PORT_SOURCES)
sources_from(${PORT}/pico9918.mk PICO9918_SRCS ${PICO9918} PICO9918_SOURCES)
sources_from(${PORT}/zlib.mk ZLIB_SRCS ${ZLIB} ZLIB_SOURCES)
list(APPEND PORT_SOURCES ${PORT}/platform.c ${PORT}/menu.c ${PORT}/osd.c
	${PORT}/usbsticks.c ${PORT}/profiles.c ${ROOT}/src/update/update_stub.c)

# Other people's code, each with its own flags (as in the .mk files) and
# without warnings.
add_library(adamcore OBJECT ${ADAMCORE_SOURCES})
target_include_directories(adamcore PRIVATE ${ADAMCORE}/include ${ADAMCORE}/src)

set(PICO9918_DEFINES PICO9918_STATIC PICO9918_NO_SPLASH=1 PICO9918_TEXT80_8BPP=1
	PICO9918_ASSET_PIXEL_SIZE=2)
set(PICO9918_INCLUDES ${PORT}/pico9918 ${PICO9918})
add_library(pico9918 OBJECT ${PICO9918_SOURCES})
target_compile_definitions(pico9918 PRIVATE ${PICO9918_DEFINES})
target_include_directories(pico9918 PRIVATE ${PICO9918_INCLUDES} ${PICO9918}/gpu)
target_compile_options(pico9918 PRIVATE -include pico9918_host.h)

add_library(portzlib OBJECT ${ZLIB_SOURCES})
target_compile_definitions(portzlib PRIVATE HAVE_UNISTD_H=1)
foreach(lib adamcore pico9918 portzlib)
	target_compile_options(${lib} PRIVATE -w)
endforeach()

set(APP_SOURCES host_sdl.c script.c)
if(APPLE)
	set(MAC_ICON ${CMAKE_CURRENT_SOURCE_DIR}/icon/openadam.icns)
	set_source_files_properties(${MAC_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	list(APPEND APP_SOURCES ${MAC_ICON})
endif()

if(WIN32)
	enable_language(RC)
	list(APPEND APP_SOURCES openadam.rc)
endif()

add_executable(openadam WIN32 MACOSX_BUNDLE ${APP_SOURCES} ${PORT_SOURCES})
target_compile_definitions(openadam PRIVATE BMADAM_HOST_LIBC BMADAM_DESKTOP
	BMADAM_VERSION="${OPENADAM_VERSION}")
target_include_directories(openadam PRIVATE ${PORT} ${ADAMCORE}/include ${ADAMCORE}/src ${ZLIB})
target_compile_options(openadam PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
	-Werror=implicit-function-declaration
	$<$<C_COMPILER_ID:GNU>:-Wno-format-truncation>)
set_source_files_properties(${PORT}/f18a.c PROPERTIES
	COMPILE_DEFINITIONS "${PICO9918_DEFINES}"
	INCLUDE_DIRECTORIES "${PICO9918_INCLUDES}"
	COMPILE_OPTIONS "-include;pico9918_host.h")
target_link_libraries(openadam PRIVATE adamcore pico9918 portzlib SDL3::SDL3 miniz)
if(UNIX AND NOT APPLE)
	target_link_libraries(openadam PRIVATE m)
endif()

if(WIN32)
	target_link_libraries(openadam PRIVATE ws2_32)
	# POSIX bits the port uses that MinGW lacks (mkdir's mode, fsync)
	target_compile_options(openadam PRIVATE
		$<$<COMPILE_LANGUAGE:C>:-include ${CMAKE_CURRENT_SOURCE_DIR}/compat.h>)
	# one .exe: no MinGW DLLs beside it
	target_link_options(openadam PRIVATE -static -static-libgcc)
endif()

set_target_properties(openadam PROPERTIES
	OUTPUT_NAME OpenAdam
	MACOSX_BUNDLE_BUNDLE_NAME OpenAdam
	MACOSX_BUNDLE_GUI_IDENTIFIER com.github.jhonnaker1.openadam
	MACOSX_BUNDLE_ICON_FILE openadam.icns
	MACOSX_BUNDLE_BUNDLE_VERSION ${OPENADAM_VERSION}
	MACOSX_BUNDLE_SHORT_VERSION_STRING ${OPENADAM_VERSION})
