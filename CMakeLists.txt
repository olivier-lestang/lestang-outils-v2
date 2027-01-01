# Lot 653: the socle of the Godot migration. The root pins the
# godot-cpp of the house ( tag 10.0.1-stable, commit 7d69bf21 )
# through FetchContent, the api answers 4.7 the official way of
# godot-cpp 10, and native/app builds the extension the scene
# of godot/ calls.
cmake_minimum_required(VERSION 3.24)
project(lestang-outils LANGUAGES CXX)

include(FetchContent)

# The pinned bindings: the commit walks the tag 10.0.1-stable of
# godot-cpp, GIT_SHALLOW keeps the fetch of the house light and
# the _deps of the build tree survive between the runs of the
# band ( the work trees of the house never walk away ).
set(LESTANG_GODOT_CPP_COMMIT "7d69bf214ce5f4bd2a75ce9047f606bdd536e679")
set(GODOTCPP_API_VERSION "4.7" CACHE STRING "The Godot api the bindings answer")

FetchContent_Declare(
    godot-cpp
    GIT_REPOSITORY https://github.com/godotengine/godot-cpp.git
    GIT_TAG ${LESTANG_GODOT_CPP_COMMIT}
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(godot-cpp)

add_subdirectory(native/app)
