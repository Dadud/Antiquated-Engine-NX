cmake_minimum_required(VERSION 3.20)

project(AntiquatedEngine LANGUAGES CXX)

include(CTest)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Threads REQUIRED)
    set(ANTIQUE_CODEUTIL_TARGET CodeUtilLinux)

    # Keep this source list aligned with Pub/Projects/CodeUtilLinux.vcxproj.
    add_library(CodeUtilLinux STATIC
        Pub/LibCode/CodeUtil/Archive.cpp
        Pub/LibCode/CodeUtil/StringFunctions.cpp
        Pub/LibCode/CodeUtil/SysCommon.cpp
        Pub/LibCode/CodeUtil/SysUnix.c
        Pub/LibCode/CodeUtil/SysUnixConsole.c
    )

    # The legacy Linux project compiles these .c files as C++ too.
    set_source_files_properties(
        Pub/LibCode/CodeUtil/SysUnix.c
        Pub/LibCode/CodeUtil/SysUnixConsole.c
        PROPERTIES LANGUAGE CXX
    )

    target_include_directories(CodeUtilLinux PUBLIC Pub/Include Pub/LibCode/CodeUtil)
    target_compile_definitions(CodeUtilLinux PRIVATE UNIX)
    target_link_libraries(CodeUtilLinux PUBLIC Threads::Threads)
    target_compile_features(CodeUtilLinux PUBLIC cxx_std_11)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # Match the existing Linux project, which already requires this for legacy code.
        target_compile_options(CodeUtilLinux PRIVATE -fpermissive)
    endif()

    if(BUILD_TESTING)
        add_executable(CodeUtilLinuxSmokeTest Tests/CodeUtilLinux/CodeUtilLinuxSmokeTest.cpp)
        target_link_libraries(CodeUtilLinuxSmokeTest PRIVATE CodeUtilLinux)
        add_test(NAME CodeUtilLinuxSmokeTest COMMAND CodeUtilLinuxSmokeTest)
    endif()
elseif(WIN32)
    set(ANTIQUE_CODEUTIL_TARGET CodeUtilWindows)
    # Keep this source list aligned with Pub/Projects/CodeUtil.vcxproj.
    add_library(CodeUtilWindows STATIC
        Pub/LibCode/CodeUtil/Archive.cpp
        Pub/LibCode/CodeUtil/AsyncFile.cpp
        Pub/LibCode/CodeUtil/StringFunctions.cpp
        Pub/LibCode/CodeUtil/SysCommon.cpp
        Pub/LibCode/CodeUtil/SysProfiling.cpp
        Pub/LibCode/CodeUtil/SysWindows.cpp
    )

    target_include_directories(CodeUtilWindows PUBLIC Pub/Include Pub/LibCode/CodeUtil)
    target_compile_definitions(CodeUtilWindows PRIVATE WIN32 _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
    target_link_libraries(CodeUtilWindows PUBLIC ws2_32)
    target_compile_features(CodeUtilWindows PUBLIC cxx_std_11)

    if(BUILD_TESTING)
        add_executable(CodeUtilWindowsSmokeTest Tests/CodeUtilWindows/CodeUtilWindowsSmokeTest.cpp)
        target_link_libraries(CodeUtilWindowsSmokeTest PRIVATE CodeUtilWindows)
        add_test(NAME CodeUtilWindowsSmokeTest COMMAND CodeUtilWindowsSmokeTest)
    endif()
else()
    message(FATAL_ERROR "CMake currently supports the CodeUtil targets on Windows and Linux only.")
endif()

# Keep this portable GameCommon source set aligned with GameCommonUtilities.vcxproj.
add_library(GameCommonUtilities STATIC
    GameCommon/Util/SortedList.cpp
    GameCommon/Util/StringFunctions.cpp
)
target_include_directories(GameCommonUtilities PUBLIC
    Pub/Include
    Pub/LibCode/CodeUtil
    GameCommon/Util
)
target_link_libraries(GameCommonUtilities PUBLIC ${ANTIQUE_CODEUTIL_TARGET})
target_compile_features(GameCommonUtilities PUBLIC cxx_std_11)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(GameCommonUtilities PRIVATE UNIX)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(GameCommonUtilities PRIVATE -fpermissive)
    endif()
else()
    target_compile_definitions(GameCommonUtilities PRIVATE WIN32 _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
endif()

if(BUILD_TESTING)
    add_executable(GameCommonUtilitiesSmokeTest Tests/GameCommonUtilities/GameCommonUtilitiesSmokeTest.cpp)
    target_link_libraries(GameCommonUtilitiesSmokeTest PRIVATE GameCommonUtilities)
    add_test(NAME GameCommonUtilitiesSmokeTest COMMAND GameCommonUtilitiesSmokeTest)
endif()
