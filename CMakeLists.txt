cmake_minimum_required (VERSION 3.20)

project("Project_New_Reign_Nemesis" VERSION 2.0.0 LANGUAGES CXX)

include(CTest)

option(NEMESIS_CLI_ONLY "Build only the headless CLI engine and Havok converter" OFF)
option(NEMESIS_ENABLE_PYTHON_HOOKS "Enable Python pre/post hooks in Nemesis_Engine" ON)

add_subdirectory("Nemesis_Havok")
add_subdirectory("Nemesis_Core_Engine")
if(NOT NEMESIS_CLI_ONLY)
    add_subdirectory("Nemesis_App")
    add_subdirectory("Nemesis_PatchExtractor")
endif()

set(NEMESIS_TEST_ENV_DIR
    "${CMAKE_SOURCE_DIR}/test environment テースト"
    CACHE PATH "Path to local Nemesis test environment root"
)

set(NEMESIS_RELEASE_DIR
    "${CMAKE_BINARY_DIR}/release"
    CACHE PATH "Output directory for packaged Nemesis release archives"
)

set(NEMESIS_RELEASE_VERSION
    "v2.0-alpha"
    CACHE STRING "Version tag embedded in packaged release archive filename"
)

set(NEMESIS_BASE_MESHES_DIR
    "${NEMESIS_TEST_ENV_DIR}/data/meshes"
    CACHE PATH "Directory containing base vanilla .nemx and nemesis_animation*.txt files for release packaging"
)

if(NOT NEMESIS_CLI_ONLY)
    add_custom_target(sync_test_env
        COMMAND "${CMAKE_COMMAND}"
            "-DNEMESIS_TEST_ENV_DIR=${NEMESIS_TEST_ENV_DIR}"
            "-DNEMESIS_ASSETS_DIR=${CMAKE_SOURCE_DIR}/assets/nemesis_engine"
            "-DNEMESIS_DEPLOY_DIR=${CMAKE_BINARY_DIR}/Deploy"
            "-DNEMESIS_APP_BIN=$<TARGET_FILE:Nemesis_App>"
            "-DNEMESIS_EXTRACTOR_BIN=$<TARGET_FILE:Nemesis_PatchExtractor>"
            "-DNEMESIS_ENGINE_BIN=$<TARGET_FILE:Nemesis_Engine>"
            "-DNEMESIS_HAVOK_BIN=$<TARGET_FILE:Nemesis_Havok>"
            "-DNEMESIS_ENGINE_DIR=$<TARGET_FILE_DIR:Nemesis_Engine>"
            -P "${CMAKE_SOURCE_DIR}/cmake/SyncTestEnv.cmake"
        DEPENDS
            Nemesis_App
            Nemesis_PatchExtractor
            Nemesis_Engine
            Nemesis_Havok
        COMMENT "Syncing built binaries, Qt runtime, and assets to ${NEMESIS_TEST_ENV_DIR}"
        VERBATIM
    )

    if(WIN32)
        get_directory_property(NEMESIS_PYTHON_DLL DIRECTORY Nemesis_Core_Engine DEFINITION Python_DLL_PATH)
    endif()

    add_custom_target(package_release
        COMMAND "${CMAKE_COMMAND}"
            "-DNEMESIS_RELEASE_DIR=${NEMESIS_RELEASE_DIR}"
            "-DNEMESIS_RELEASE_VERSION=${NEMESIS_RELEASE_VERSION}"
            "-DNEMESIS_PYTHON_DLL=${NEMESIS_PYTHON_DLL}"
            "-DNEMESIS_ASSETS_DIR=${CMAKE_SOURCE_DIR}/assets/nemesis_engine"
            "-DNEMESIS_BASE_MESHES_DIR=${NEMESIS_BASE_MESHES_DIR}"
            "-DNEMESIS_DEPLOY_DIR=${CMAKE_BINARY_DIR}/Deploy"
            "-DNEMESIS_APP_BIN=$<TARGET_FILE:Nemesis_App>"
            "-DNEMESIS_EXTRACTOR_BIN=$<TARGET_FILE:Nemesis_PatchExtractor>"
            "-DNEMESIS_ENGINE_BIN=$<TARGET_FILE:Nemesis_Engine>"
            "-DNEMESIS_HAVOK_BIN=$<TARGET_FILE:Nemesis_Havok>"
            "-DNEMESIS_ENGINE_DIR=$<TARGET_FILE_DIR:Nemesis_Engine>"
            "-DNEMESIS_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
            -P "${CMAKE_SOURCE_DIR}/cmake/PackageRelease.cmake"
        DEPENDS
            Nemesis_App
            Nemesis_PatchExtractor
            Nemesis_Engine
            Nemesis_Havok
        COMMENT "Packaging Nemesis release archive (${NEMESIS_RELEASE_VERSION}) into ${NEMESIS_RELEASE_DIR}"
        VERBATIM
    )
endif()
