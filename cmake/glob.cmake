# kf4_glob(<GLOB|GLOB_RECURSE> <variable> [options] <pattern>...): file(<GLOB|GLOB_RECURSE> ...), for patterns that
# start with a folder of the player's, whose name may have a [ in it: in a pattern it starts a set of letters, and a
# release unpacked into "Games [PC]" found none of its own sources (issue 241). So every [ in a pattern is itself;
# a pattern here cannot have a set.
function(kf4_glob mode out)
    set(arguments "")
    set(relative_next FALSE)
    foreach(argument IN LISTS ARGN)
        if(NOT relative_next) # (RELATIVE's folder is a path, not a pattern)
            cmake_path(SET argument NORMALIZE "${argument}") # (a .. after a pattern's set is not followed)
            string(REPLACE "[" "[[]" argument "${argument}")
        endif()
        string(COMPARE EQUAL "${argument}" "RELATIVE" relative_next)
        list(APPEND arguments "${argument}")
    endforeach()
    file(${mode} found ${arguments})
    set(${out} "${found}" PARENT_SCOPE)
endfunction()
