# Lot 653: the extension of the socle. One library answers the
# descriptor of godot/extensions/, the entry symbol walks
# register_types.cpp and the output names carry the template of
# their config ( template_debug, template_release ).
add_library(lestang_extension SHARED
    register_types.cpp
    socle_service.cpp
)
target_link_libraries(lestang_extension PRIVATE godot::cpp)
target_compile_features(lestang_extension PRIVATE cxx_std_17)
# Lot 673: CMake adds the shared-library suffix. Windows keeps its
# proven names byte for byte, Linux answers x86_64 and macOS stays
# host-default until its physical architecture target is validated.
if(WIN32)
    set(LESTANG_EXTENSION_PREFIX "")
    set(LESTANG_EXTENSION_PLATFORM "windows")
    set(LESTANG_EXTENSION_ARCHITECTURE ".x86_64")
elseif(APPLE)
    set(LESTANG_EXTENSION_PREFIX "lib")
    set(LESTANG_EXTENSION_PLATFORM "macos")
    set(LESTANG_EXTENSION_ARCHITECTURE "")
elseif(UNIX)
    set(LESTANG_EXTENSION_PREFIX "lib")
    set(LESTANG_EXTENSION_PLATFORM "linux")
    set(LESTANG_EXTENSION_ARCHITECTURE ".x86_64")
else()
    message(FATAL_ERROR "The Godot socle supports Windows, Linux and macOS desktop builds")
endif()

set_target_properties(lestang_extension PROPERTIES
    PREFIX "${LESTANG_EXTENSION_PREFIX}"
    OUTPUT_NAME "lestang_extension.${LESTANG_EXTENSION_PLATFORM}.template_$<LOWER_CASE:$<CONFIG>>${LESTANG_EXTENSION_ARCHITECTURE}"
)
