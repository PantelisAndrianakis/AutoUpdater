cmake_minimum_required(VERSION 3.20)
project(AutoUpdater LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

# Every executable lands in Bin, without a per configuration subfolder.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_SOURCE_DIR}/Bin>)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Static runtime for every target, including the fetched libraries, so the executables need no redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
FetchContent_Declare(raylib URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
FetchContent_Declare(miniz URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip)
FetchContent_MakeAvailable(raylib miniz)

add_library(Miniz STATIC ${miniz_SOURCE_DIR}/miniz.c)
target_include_directories(Miniz PUBLIC ${miniz_SOURCE_DIR})

add_library(Common STATIC Source/Common/Ini.cpp Source/Common/PackageBuilder.cpp Source/Common/PlatformLinux.cpp Source/Common/PlatformWindows.cpp Source/Common/Sha256.cpp Source/Common/Updater.cpp Source/Common/Utility.cpp)
target_include_directories(Common PUBLIC Source/Common)
target_link_libraries(Common PUBLIC Miniz)
if(WIN32)
	target_link_libraries(Common PUBLIC winhttp crypt32 shell32 ole32 uuid)
else()
	find_package(CURL REQUIRED)
	find_package(Threads REQUIRED)
	target_link_libraries(Common PUBLIC CURL::libcurl Threads::Threads)
endif()

# Skin and widgets shared by both windows.
add_library(Gui STATIC Source/Gui/Skin.cpp Source/Gui/Widgets.cpp)
target_include_directories(Gui PUBLIC Source/Gui)
target_link_libraries(Gui PUBLIC Common raylib)

add_executable(Launcher WIN32 Source/Launcher/Main.cpp)
target_link_libraries(Launcher PRIVATE Gui)

add_executable(PackageCreator WIN32 Source/PackageCreator/Main.cpp)
target_link_libraries(PackageCreator PRIVATE Gui)
if(WIN32)
	target_sources(Launcher PRIVATE Resources/Windows/Launcher.rc)
	target_sources(PackageCreator PRIVATE Resources/Windows/Launcher.rc)
endif()

add_executable(Tests Source/Tests/Main.cpp)
target_link_libraries(Tests PRIVATE Common)

if(MSVC)
	target_compile_options(Common PUBLIC /utf-8 /W3)
	target_compile_definitions(Common PUBLIC _CRT_SECURE_NO_WARNINGS)
	set_target_properties(Launcher PackageCreator PROPERTIES LINK_FLAGS "/ENTRY:mainCRTStartup")
elseif(MINGW)
	target_link_options(Common PUBLIC -static)
endif()

# The launcher reads its configuration and skins from its own folder.
add_custom_command(TARGET Gui POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/Resources/Launcher.ini ${CMAKE_SOURCE_DIR}/Bin/Launcher.ini COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Resources/Skins ${CMAKE_SOURCE_DIR}/Bin/Skins)
