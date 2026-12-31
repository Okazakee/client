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

# --- E06 serverless testroom (opt-in) ----------------------------------------
# The testroom harness (driver, pack, CI runner) lives in its own repository.
# Point E06_TESTROOM_HARNESS at a checkout to expose the suite to CTest; with
# the variable empty the build is unchanged.  The tests skip (exit 77) when the
# harness checkout has no ci/ runner yet.
set(E06_TESTROOM_HARNESS "" CACHE PATH
    "e06-testroom harness checkout (enables the E06 CTest tests)")
set(E06_TESTROOM_GOLDEN_DIR "$ENV{HOME}/openmt2/test-results/e06-golden" CACHE PATH
    "E06 testroom reference goldens (one <scenario>.png per scenario)")
set(E06_TESTROOM_STDLIB "$ENV{HOME}/openmt2/test-results/e06-run/lib_real" CACHE PATH
    "CPython 2.7 stdlib used by the E06 testroom")
set(E06_TESTROOM_RUN_DIR "" CACHE PATH
    "E06 testroom run dir (default: <build>/e06-run-<label>; with E06_TESTROOM_HEADLESS the headless wrapper refuses a dir inside the harness root, so point it outside, e.g. /tmp/e06-run-<label>)")
set(E06_TESTROOM_SCENARIOS "" CACHE STRING
    "Space-separated scenario list for e06_testroom_run (default: the runner's six)")
set(E06_TESTROOM_TIMEOUT 40 CACHE STRING
    "Per-scenario timeout in seconds for the E06 testroom (E06_TIMEOUT)")
set(E06_TESTROOM_BUILD "" CACHE PATH
    "Client binary under test for the E06 testroom (default: <build>/openmt2)")
option(E06_TESTROOM_HEADLESS
    "Run the E06 testroom through <harness>/ci/e06_ci_headless.sh" OFF)

if(BUILD_TESTS AND E06_TESTROOM_HARNESS AND TARGET openmt2)
    set(_e06_label "gl")
    if(DEFINED NEOETER_RENDERER AND NOT NEOETER_RENDERER STREQUAL "")
        string(TOLOWER "${NEOETER_RENDERER}" _e06_label)
    endif()

    # testroom_ci.sh takes --label NAME; the headless wrapper takes the label
    # positionally: testroom_ci_headless.sh <gl|vk|gles> [testroom_ci.sh options...].
    if(E06_TESTROOM_HEADLESS)
        set(_e06_runner "${E06_TESTROOM_HARNESS}/ci/testroom_ci_headless.sh")
        set(_e06_label_args "${_e06_label}")
    else()
        set(_e06_runner "${E06_TESTROOM_HARNESS}/ci/testroom_ci.sh")
        set(_e06_label_args --label "${_e06_label}")
    endif()
    if(NOT EXISTS "${_e06_runner}")
        message(WARNING "E06 testroom: ${_e06_runner} not found; the e06_testroom tests will skip (exit 77)")
    endif()

    if(E06_TESTROOM_RUN_DIR)
        set(_e06_run_dir "${E06_TESTROOM_RUN_DIR}")
    else()
        set(_e06_run_dir "${CMAKE_BINARY_DIR}/e06-run-${_e06_label}")
    endif()

    # The harness runner reads its knobs from the environment.
    if(E06_TESTROOM_BUILD)
        set(_e06_build "${E06_TESTROOM_BUILD}")
    else()
        set(_e06_build "${CMAKE_BINARY_DIR}/openmt2")
    endif()

    set(_e06_env
        "TESTROOM_BUILD=${_e06_build}"
        "TESTROOM_RUN_DIR=${_e06_run_dir}"
        "TESTROOM_GOLDEN_DIR=${E06_TESTROOM_GOLDEN_DIR}"
        "TESTROOM_STDLIB=${E06_TESTROOM_STDLIB}"
        "TESTROOM_TIMEOUT=${E06_TESTROOM_TIMEOUT}"
    )
    set(_e06_helper "${CMAKE_CURRENT_SOURCE_DIR}/cmake/e06_testroom_ctest.sh")

    set(_e06_run_cmd /bin/sh "${_e06_helper}" "${_e06_runner}" ${_e06_label_args} --run-only)
    if(NOT E06_TESTROOM_SCENARIOS STREQUAL "")
        list(APPEND _e06_run_cmd --scenarios "${E06_TESTROOM_SCENARIOS}")
    endif()

    enable_testing()
    add_test(NAME e06_testroom_selftest
        COMMAND /bin/sh "${_e06_helper}" "${_e06_runner}"
                ${_e06_label_args} --selftest-only)
    add_test(NAME e06_testroom_run COMMAND ${_e06_run_cmd})

    set_tests_properties(e06_testroom_selftest e06_testroom_run PROPERTIES
        ENVIRONMENT "${_e06_env}"
        TIMEOUT 300
        SKIP_RETURN_CODE 77
        LABELS "e06;integration")
    set_tests_properties(e06_testroom_run PROPERTIES DEPENDS e06_testroom_selftest)
    message(STATUS "E06 testroom: CTest tests registered (label ${_e06_label}, runner ${_e06_runner})")
endif()
