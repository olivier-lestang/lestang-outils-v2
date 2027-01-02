# Lot 653: the socle of the Godot migration. The root pins the
# godot-cpp of the house ( tag 10.0.1-stable, commit 7d69bf21 )
# through FetchContent, the api answers 4.7 the official way of
# godot-cpp 10, and native/app builds the extension the scene
# of godot/ calls.
cmake_minimum_required(VERSION 3.24)
project(lestang-outils LANGUAGES CXX)

include(CTest)

include(FetchContent)

# The pinned bindings: the commit walks the tag 10.0.1-stable of
# godot-cpp, GIT_SHALLOW keeps the fetch of the house light and
# the _deps of the build tree survive between the runs of the
# band ( the work trees of the house never walk away ).
set(LESTANG_GODOT_CPP_COMMIT "7d69bf214ce5f4bd2a75ce9047f606bdd536e679")
set(GODOTCPP_API_VERSION "4.7" CACHE STRING "The Godot api the bindings answer")

# Lot 672: godot-cpp defaults to template_debug even for a Release
# build. Pin its target before FetchContent so the DLL name and the
# bindings it links answer the same template.
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(GODOTCPP_TARGET "template_release" CACHE STRING "The Godot target the bindings answer" FORCE)
else()
    set(GODOTCPP_TARGET "template_debug" CACHE STRING "The Godot target the bindings answer" FORCE)
endif()

FetchContent_Declare(
    godot-cpp
    GIT_REPOSITORY https://github.com/godotengine/godot-cpp.git
    GIT_TAG ${LESTANG_GODOT_CPP_COMMIT}
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(godot-cpp)

add_subdirectory(native/app)

# Lot 673: the existing portable smokes answer through CTest on every
# desktop preset. They need only a C++17 compiler and native/common.
if(BUILD_TESTING)
    add_executable(lestang_resource_limits_smoke
        native/common/resource_limits_smoke.cpp
    )
    target_include_directories(lestang_resource_limits_smoke PRIVATE
        "${CMAKE_SOURCE_DIR}/native/common"
    )
    target_compile_features(lestang_resource_limits_smoke PRIVATE cxx_std_17)
    add_test(NAME native_resource_limits_smoke COMMAND lestang_resource_limits_smoke)

    add_executable(lestang_pdf_render_contract_smoke
        native/common/pdf_render_contract_smoke.cpp
    )
    target_include_directories(lestang_pdf_render_contract_smoke PRIVATE
        "${CMAKE_SOURCE_DIR}/native/common"
    )
    target_compile_features(lestang_pdf_render_contract_smoke PRIVATE cxx_std_17)
    add_test(NAME native_pdf_render_contract_smoke COMMAND lestang_pdf_render_contract_smoke)

    set_tests_properties(
        native_resource_limits_smoke
        native_pdf_render_contract_smoke
        PROPERTIES TIMEOUT 60
    )

    # The headless check is opt-in. The caller stages the extension binaries
    # and warms the Godot import caches before asking CTest to run it.
    set(LESTANG_GODOT_EXE "" CACHE FILEPATH "Optional Godot executable for the headless socle test")
    if(LESTANG_GODOT_EXE AND EXISTS "${LESTANG_GODOT_EXE}")
        add_test(
            NAME godot_socle_headless
            COMMAND "${LESTANG_GODOT_EXE}" --headless --path "${CMAKE_SOURCE_DIR}/godot" -s res://tests/socle_check.gd
        )
        set_tests_properties(godot_socle_headless PROPERTIES TIMEOUT 60)
    endif()
endif()
