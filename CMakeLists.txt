cmake_minimum_required(VERSION 3.16)
project(extDB3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

option(BUILD_EXTENSION "Build extDB3 shared library" ON)
option(BUILD_TEST_APP "Build extDB3 standalone test executable" OFF)
option(BUILD_32BIT "Build 32-bit x86 binaries on Linux (-m32)" OFF)
option(USE_TBB_MALLOC "Use Intel TBB scalable allocator" OFF)
option(DEBUG_LOGGING "Enable extDB3 debug logging" OFF)
option(DEBUG_TESTING "Enable extDB3 console testing output" OFF)

set(EXTDB3_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/msvc/extDB3/extDB3/src")
set(EXTDB3_3RDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Optional/legacy/original_source_code/3rdparty")

set(EXTDB3_COMMON_SOURCES
    "${EXTDB3_SRC_DIR}/ext.cpp"
    "${EXTDB3_SRC_DIR}/sqfparser.cpp"
    "${EXTDB3_SRC_DIR}/mariaDB/binder.cpp"
    "${EXTDB3_SRC_DIR}/mariaDB/connector.cpp"
    "${EXTDB3_SRC_DIR}/mariaDB/pool.cpp"
    "${EXTDB3_SRC_DIR}/mariaDB/query.cpp"
    "${EXTDB3_SRC_DIR}/mariaDB/session.cpp"
    "${EXTDB3_SRC_DIR}/mariaDB/statement.cpp"
    "${EXTDB3_SRC_DIR}/md5/md5.cpp"
    "${EXTDB3_SRC_DIR}/protocols/log.cpp"
    "${EXTDB3_SRC_DIR}/protocols/sql.cpp"
    "${EXTDB3_SRC_DIR}/protocols/sql_custom.cpp"
)

if(USE_TBB_MALLOC)
    list(APPEND EXTDB3_COMMON_SOURCES "${EXTDB3_SRC_DIR}/memory_allocator.cpp")
endif()

# Boost is header-only for all remaining extDB3 usage (asio, property_tree, algorithm, date_time)
find_package(Boost REQUIRED)

# MariaDB Connector/C (supports passing custom static build via -DMARIADB_INCLUDE_DIR / -DMARIADB_LIBRARY)
if(NOT MARIADB_INCLUDE_DIR)
    find_path(MARIADB_INCLUDE_DIR
        NAMES mariadb/mysql.h
        PATHS /usr/include /usr/local/include
    )
endif()

if(NOT MARIADB_LIBRARY)
    find_library(MARIADB_LIBRARY
        NAMES mariadbclient libmariadbclient.a mariadb
        PATHS /usr/lib /usr/lib/x86_64-linux-gnu /usr/lib/i386-linux-gnu /usr/local/lib /usr/local/lib/mariadb
    )
endif()

if(NOT MARIADB_INCLUDE_DIR OR NOT MARIADB_LIBRARY)
    message(FATAL_ERROR "MariaDB Connector/C not found. Pass -DMARIADB_INCLUDE_DIR and -DMARIADB_LIBRARY.")
endif()

message(STATUS "Boost include dir   : ${Boost_INCLUDE_DIRS}")
message(STATUS "MariaDB include dir : ${MARIADB_INCLUDE_DIR}")
message(STATUS "MariaDB library     : ${MARIADB_LIBRARY}")

set(MARIADB_EXTRA_LIBS "" CACHE STRING "Extra libraries required when linking static libmariadbclient.a")

if(UNIX)
    if(BUILD_32BIT)
        set(EXTDB3_IS_32BIT TRUE)
    elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(EXTDB3_IS_32BIT TRUE)
    else()
        set(EXTDB3_IS_32BIT FALSE)
    endif()
else()
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(EXTDB3_IS_32BIT TRUE)
    else()
        set(EXTDB3_IS_32BIT FALSE)
    endif()
endif()

if(EXTDB3_IS_32BIT)
    set(EXTDB3_LIB_NAME "extDB3")
    set(EXTDB3_TEST_NAME "extDB3-test")
else()
    set(EXTDB3_LIB_NAME "extDB3_x64")
    set(EXTDB3_TEST_NAME "extDB3-test_x64")
endif()

function(extdb3_configure_target TARGET_NAME)
    target_include_directories(${TARGET_NAME} PRIVATE
        "${EXTDB3_SRC_DIR}"
        "${EXTDB3_3RDPARTY_DIR}"
        "${Boost_INCLUDE_DIRS}"
        "${MARIADB_INCLUDE_DIR}"
    )

    target_compile_definitions(${TARGET_NAME} PRIVATE
        BOOST_ALL_NO_LIB
        BOOST_ERROR_CODE_HEADER_ONLY
        BOOST_SYSTEM_NO_LIB
        BOOST_DATE_TIME_NO_LIB
    )

    if(USE_TBB_MALLOC)
        target_compile_definitions(${TARGET_NAME} PRIVATE TBB_MALLOC)
    endif()
    if(DEBUG_LOGGING)
        target_compile_definitions(${TARGET_NAME} PRIVATE DEBUG_LOGGING)
    endif()
    if(DEBUG_TESTING)
        target_compile_definitions(${TARGET_NAME} PRIVATE DEBUG_TESTING)
    endif()

    if(UNIX)
        target_compile_options(${TARGET_NAME} PRIVATE
            -fPIC
            -fvisibility=hidden
            -fvisibility-inlines-hidden
            -ffunction-sections
            -fdata-sections
            -Wall
            -Wextra
            -Wno-unused-parameter
        )
        if(BUILD_32BIT)
            target_compile_options(${TARGET_NAME} PRIVATE -m32)
            target_link_options(${TARGET_NAME} PRIVATE -m32)
        endif()

        target_link_options(${TARGET_NAME} PRIVATE
            -static-libstdc++
            -static-libgcc
            -Wl,--gc-sections
            -Wl,--exclude-libs,ALL
        )

        target_link_libraries(${TARGET_NAME} PRIVATE
            "${MARIADB_LIBRARY}"
            ${MARIADB_EXTRA_LIBS}
            dl
            pthread
        )
    elseif(MSVC)
        target_compile_definitions(${TARGET_NAME} PRIVATE
            WIN32_LEAN_AND_MEAN
            NOMINMAX
            UNICODE
            _UNICODE
            _WIN32_WINNT=0x0601
        )
        target_compile_options(${TARGET_NAME} PRIVATE /wd4996 /EHsc /MT)
        target_link_libraries(${TARGET_NAME} PRIVATE
            "${MARIADB_LIBRARY}"
            ${MARIADB_EXTRA_LIBS}
            user32
            advapi32
            bcrypt
            crypt32
            secur32
            shlwapi
            iphlpapi
            ws2_32
        )
    endif()
endfunction()

if(BUILD_EXTENSION)
    set(EXT_SOURCES ${EXTDB3_COMMON_SOURCES} "${EXTDB3_SRC_DIR}/main.cpp")
    if(WIN32)
        if(DEBUG_LOGGING)
            list(APPEND EXT_SOURCES "${EXTDB3_SRC_DIR}/dll-debug.rc")
        else()
            list(APPEND EXT_SOURCES "${EXTDB3_SRC_DIR}/dll.rc")
        endif()
    endif()

    add_library(${EXTDB3_LIB_NAME} SHARED ${EXT_SOURCES})
    set_target_properties(${EXTDB3_LIB_NAME} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${EXTDB3_LIB_NAME}"
    )
    extdb3_configure_target(${EXTDB3_LIB_NAME})
    if(UNIX)
        set(EXTDB3_VERSION_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/extdb3_exports.map")
        file(WRITE "${EXTDB3_VERSION_SCRIPT}" "{\n  global:\n    RVExtension;\n    RVExtensionVersion;\n    RVExtensionArgs;\n    RVExtensionRegisterCallback;\n  local:\n    *;\n};\n")
        target_link_options(${EXTDB3_LIB_NAME} PRIVATE "-Wl,--version-script=${EXTDB3_VERSION_SCRIPT}")
    endif()
endif()

if(BUILD_TEST_APP)
    add_executable(${EXTDB3_TEST_NAME} ${EXTDB3_COMMON_SOURCES} "${EXTDB3_SRC_DIR}/test.cpp")
    target_compile_definitions(${EXTDB3_TEST_NAME} PRIVATE TEST_APP)
    extdb3_configure_target(${EXTDB3_TEST_NAME})
endif()
