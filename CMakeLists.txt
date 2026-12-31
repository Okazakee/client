cmake_minimum_required(VERSION 3.20)
project(Client VERSION 0.1.8 LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(OPENMT2_CLIENT_VERSION "${PROJECT_VERSION}")

# Game layer: GameLib + UserInterface. One header root, one
# directory per package. Depends on neoeter and neoeter-python.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CLIENT_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
include_directories("${CLIENT_INCLUDE_DIR}")

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(CLIENT_STANDALONE_DEFAULT ON)
else()
    set(CLIENT_STANDALONE_DEFAULT OFF)
endif()

option(CLIENT_STANDALONE "Build the client on its own" ${CLIENT_STANDALONE_DEFAULT})
option(CLIENT_DOWNLOAD_NEOETER "Download a prebuilt Neoeter release instead of building it" ${CLIENT_STANDALONE_DEFAULT})

set(NEOETER_VERSION "latest" CACHE STRING "Neoeter release version, or 'latest'")
set(NEOETER_SHA256 "" CACHE STRING "SHA256 of the Neoeter release archive")
set(NEOETER_ASSET_PLATFORM "" CACHE STRING "Override the Neoeter release platform suffix")
set(NEOETER_GIT_TAG "main" CACHE STRING "neoeter git tag when building from source")
set(NEOETER_PYTHON_GIT_TAG "main" CACHE STRING "neoeter-python git tag")

if(CLIENT_STANDALONE)
    include(FetchContent)

    if(CLIENT_DOWNLOAD_NEOETER)
        if(NEOETER_VERSION STREQUAL "latest")
            set(_neoeter_latest_json "${CMAKE_BINARY_DIR}/_deps/neoeter-latest.json")
            file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/_deps")
            file(DOWNLOAD "https://api.github.com/repos/open-mt2/neoeter/releases/latest"
                "${_neoeter_latest_json}"
                HTTPHEADER "Accept: application/vnd.github+json"
                TLS_VERIFY ON
                STATUS _neoeter_latest_status)
            list(GET _neoeter_latest_status 0 _neoeter_latest_code)
            if(NOT _neoeter_latest_code EQUAL 0)
                list(GET _neoeter_latest_status 1 _neoeter_latest_message)
                message(FATAL_ERROR "Could not resolve the latest Neoeter release: ${_neoeter_latest_message}")
            endif()
            file(READ "${_neoeter_latest_json}" _neoeter_latest_text)
            string(JSON _neoeter_latest_tag ERROR_VARIABLE _neoeter_latest_error
                GET "${_neoeter_latest_text}" tag_name)
            if(_neoeter_latest_error)
                message(FATAL_ERROR "Could not parse the latest Neoeter release: ${_neoeter_latest_error}")
            endif()
            string(REGEX REPLACE "^v" "" NEOETER_VERSION "${_neoeter_latest_tag}")
            message(STATUS "Neoeter latest release: ${NEOETER_VERSION}")
        endif()

        if(NOT NEOETER_ASSET_PLATFORM)
            if(WIN32)
                set(NEOETER_ASSET_PLATFORM "windows-x86_64")
            elseif(APPLE)
                set(NEOETER_ASSET_PLATFORM "darwin-x86_64")
            else()
                set(NEOETER_ASSET_PLATFORM "linux-x86_64")
            endif()
        endif()

        set(_neoeter_asset "neoeter-${NEOETER_VERSION}-${NEOETER_ASSET_PLATFORM}.tar.gz")
        set(_neoeter_url "https://github.com/open-mt2/neoeter/releases/download/v${NEOETER_VERSION}/${_neoeter_asset}")
        set(_neoeter_root "${CMAKE_BINARY_DIR}/_deps")
        set(_neoeter_archive "${_neoeter_root}/${_neoeter_asset}")
        set(_neoeter_dir "${_neoeter_root}/neoeter-${NEOETER_VERSION}-${NEOETER_ASSET_PLATFORM}")

        if(NOT EXISTS "${_neoeter_dir}/lib/cmake/Neoeter/NeoeterConfig.cmake")
            file(MAKE_DIRECTORY "${_neoeter_root}")

            if(NOT NEOETER_SHA256)
                file(DOWNLOAD "${_neoeter_url}.sha256" "${_neoeter_archive}.sha256"
                    TLS_VERIFY ON
                    STATUS _neoeter_sha_status)
                list(GET _neoeter_sha_status 0 _neoeter_sha_code)
                if(_neoeter_sha_code EQUAL 0)
                    file(READ "${_neoeter_archive}.sha256" _neoeter_sha_text)
                    string(REGEX MATCH "^[0-9a-fA-F]+" NEOETER_SHA256 "${_neoeter_sha_text}")
                endif()
            endif()

            if(NEOETER_SHA256)
                file(DOWNLOAD "${_neoeter_url}" "${_neoeter_archive}"
                    EXPECTED_HASH SHA256=${NEOETER_SHA256}
                    TLS_VERIFY ON
                    STATUS _neoeter_status)
            else()
                file(DOWNLOAD "${_neoeter_url}" "${_neoeter_archive}"
                    TLS_VERIFY ON
                    STATUS _neoeter_status)
            endif()

            list(GET _neoeter_status 0 _neoeter_status_code)
            if(NOT _neoeter_status_code EQUAL 0)
                list(GET _neoeter_status 1 _neoeter_status_message)
                message(FATAL_ERROR "Neoeter download failed: ${_neoeter_status_message} (${_neoeter_url})")
            endif()

            file(ARCHIVE_EXTRACT INPUT "${_neoeter_archive}" DESTINATION "${_neoeter_root}")
        endif()

        list(PREPEND CMAKE_PREFIX_PATH "${_neoeter_dir}")
        find_package(Neoeter CONFIG REQUIRED)
        if(DEFINED Neoeter_VERSION AND NOT Neoeter_VERSION STREQUAL NEOETER_VERSION)
            message(WARNING "Neoeter package version ${Neoeter_VERSION} does not match the requested release ${NEOETER_VERSION}")
        endif()
    else()
        if(NOT NEOETER_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+")
            unset(NEOETER_VERSION CACHE)
        endif()

        FetchContent_Declare(neoeter
            GIT_REPOSITORY https://github.com/open-mt2/neoeter.git
            GIT_TAG ${NEOETER_GIT_TAG})
    endif()

    FetchContent_Declare(neoeter-python
        GIT_REPOSITORY https://github.com/open-mt2/neoeter-python.git
        GIT_TAG ${NEOETER_PYTHON_GIT_TAG})

    set(BUILD_TESTING_SAVED ${BUILD_TESTING})
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    if(CLIENT_DOWNLOAD_NEOETER)
        FetchContent_MakeAvailable(neoeter-python)
    else()
        FetchContent_MakeAvailable(neoeter neoeter-python)
    endif()
    set(BUILD_TESTING ${BUILD_TESTING_SAVED} CACHE BOOL "" FORCE)
endif()

# The packages gate their test directories on BUILD_TESTS, which only this
# top-level project defines.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    option(BUILD_TESTING "Build client tests" ON)
    set(BUILD_TESTS ${BUILD_TESTING})
    enable_testing()
endif()

# Client/Locale/Locale.h #defines the feature macros below, but the codebase
# reaches that header only through Client/UI/StdAfx.h. Translation units that do
# not include StdAfx therefore saw a different layout for the classes those
# macros guard (CPythonPlayer, hence CPythonApplication: 1560 bytes smaller in
# src/application/Application.cpp than in PythonApplication.cpp), so
# `new CPythonApplication` under-allocated and every member past the short
# allocation was written out of bounds. Define them for every client target so
# the whole binary builds against one layout.
add_compile_definitions(
    ENABLE_COSTUME_SYSTEM=1
    ENABLE_ENERGY_SYSTEM=1
    ENABLE_DRAGON_SOUL_SYSTEM=1
    ENABLE_NEW_EQUIPMENT_SYSTEM=1
)

foreach(_package IN ITEMS protocol gamedata map game session ui script application)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/${_package}/CMakeLists.txt")
        add_subdirectory("src/${_package}" "${CMAKE_BINARY_DIR}/src/${_package}")
    else()
        message(STATUS "Client: src/${_package} not imported yet")
    endif()
endforeach()

if(TARGET openmt2 AND TARGET client_application)
    target_link_libraries(openmt2 PRIVATE client_application)
endif()

# --- testroom serverless harness (opt-in) ------------------------------------
# The testroom harness (driver, pack, CI runner) lives in its own repository.
# Point TESTROOM_HARNESS at a checkout to expose the suite to CTest; with
# the variable empty the build is unchanged.  The tests skip (exit 77) when the
# harness checkout has no ci/ runner yet.
#
# Deprecated aliases: an E06_TESTROOM_* cache variable is still honoured when
# the matching TESTROOM_* variable is not set (status note, no hard failure).
function(_testroom_legacy_alias _name _type)
    if(DEFINED E06_TESTROOM_${_name} AND NOT DEFINED TESTROOM_${_name})
        set(TESTROOM_${_name} "${E06_TESTROOM_${_name}}" CACHE ${_type}
            "deprecated E06_TESTROOM_${_name} alias; use TESTROOM_${_name}")
        message(STATUS "testroom: E06_TESTROOM_${_name} is a deprecated alias of TESTROOM_${_name}; using its value")
    endif()
endfunction()
_testroom_legacy_alias(HARNESS PATH)
_testroom_legacy_alias(GOLDEN_DIR PATH)
_testroom_legacy_alias(STDLIB PATH)
_testroom_legacy_alias(RUN_DIR PATH)
_testroom_legacy_alias(SCENARIOS STRING)
_testroom_legacy_alias(TIMEOUT STRING)
_testroom_legacy_alias(BUILD PATH)
_testroom_legacy_alias(HEADLESS BOOL)

set(TESTROOM_HARNESS "" CACHE PATH
    "testroom harness checkout (enables the testroom CTest tests)")
set(TESTROOM_GOLDEN_DIR "$ENV{HOME}/openmt2/test-results/testroom-golden" CACHE PATH
    "testroom reference goldens (one <scenario>.png per scenario)")
set(TESTROOM_STDLIB "$ENV{HOME}/openmt2/test-results/testroom-run/lib_real" CACHE PATH
    "CPython 2.7 stdlib used by the testroom")
set(TESTROOM_RUN_DIR "" CACHE PATH
    "testroom run dir (default: <build>/testroom-run-<label>; with TESTROOM_HEADLESS the headless wrapper refuses a dir inside the harness root, so point it outside, e.g. /tmp/testroom-run-<label>)")
set(TESTROOM_SCENARIOS "" CACHE STRING
    "Space-separated scenario list for testroom_run (default: the runner's six)")
set(TESTROOM_TIMEOUT 40 CACHE STRING
    "Per-scenario timeout in seconds for the testroom (TESTROOM_TIMEOUT)")
set(TESTROOM_BUILD "" CACHE PATH
    "Client binary under test for the testroom (default: <build>/openmt2)")
option(TESTROOM_HEADLESS
    "Run the testroom through <harness>/ci/testroom_ci_headless.sh" OFF)

if(BUILD_TESTS AND TESTROOM_HARNESS AND TARGET openmt2)
    set(_testroom_label "gl")
    if(DEFINED NEOETER_RENDERER AND NOT NEOETER_RENDERER STREQUAL "")
        string(TOLOWER "${NEOETER_RENDERER}" _testroom_label)
    endif()

    # testroom_ci.sh takes --label NAME; the headless wrapper takes the label
    # positionally: testroom_ci_headless.sh <gl|vk|gles> [testroom_ci.sh options...].
    if(TESTROOM_HEADLESS)
        set(_testroom_runner "${TESTROOM_HARNESS}/ci/testroom_ci_headless.sh")
        set(_testroom_label_args "${_testroom_label}")
    else()
        set(_testroom_runner "${TESTROOM_HARNESS}/ci/testroom_ci.sh")
        set(_testroom_label_args --label "${_testroom_label}")
    endif()
    if(NOT EXISTS "${_testroom_runner}")
        message(WARNING "testroom: ${_testroom_runner} not found; the testroom tests will skip (exit 77)")
    endif()

    if(TESTROOM_RUN_DIR)
        set(_testroom_run_dir "${TESTROOM_RUN_DIR}")
    else()
        set(_testroom_run_dir "${CMAKE_BINARY_DIR}/testroom-run-${_testroom_label}")
    endif()

    # The harness runner reads its knobs from the environment.
    if(TESTROOM_BUILD)
        set(_testroom_build "${TESTROOM_BUILD}")
    else()
        set(_testroom_build "${CMAKE_BINARY_DIR}/openmt2")
    endif()

    set(_testroom_env
        "TESTROOM_BUILD=${_testroom_build}"
        "TESTROOM_RUN_DIR=${_testroom_run_dir}"
        "TESTROOM_GOLDEN_DIR=${TESTROOM_GOLDEN_DIR}"
        "TESTROOM_STDLIB=${TESTROOM_STDLIB}"
        "TESTROOM_TIMEOUT=${TESTROOM_TIMEOUT}"
    )
    set(_testroom_helper "${CMAKE_CURRENT_SOURCE_DIR}/cmake/testroom_ctest.sh")

    set(_testroom_run_cmd /bin/sh "${_testroom_helper}" "${_testroom_runner}" ${_testroom_label_args} --run-only)
    if(NOT TESTROOM_SCENARIOS STREQUAL "")
        list(APPEND _testroom_run_cmd --scenarios "${TESTROOM_SCENARIOS}")
    endif()

    enable_testing()
    add_test(NAME testroom_selftest
        COMMAND /bin/sh "${_testroom_helper}" "${_testroom_runner}"
                ${_testroom_label_args} --selftest-only)
    add_test(NAME testroom_run COMMAND ${_testroom_run_cmd})

    set_tests_properties(testroom_selftest testroom_run PROPERTIES
        ENVIRONMENT "${_testroom_env}"
        TIMEOUT 300
        SKIP_RETURN_CODE 77
        LABELS "testroom;integration")
    set_tests_properties(testroom_run PROPERTIES DEPENDS testroom_selftest)
    message(STATUS "testroom: CTest tests registered (label ${_testroom_label}, runner ${_testroom_runner})")
endif()
