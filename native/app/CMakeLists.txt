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
set_target_properties(lestang_extension PROPERTIES
    PREFIX ""
    OUTPUT_NAME "lestang_extension.windows.template_$<LOWER_CASE:$<CONFIG>>.x86_64"
)
