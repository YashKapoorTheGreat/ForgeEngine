function(forge_set_compiler_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4
            /WX
            /permissive-
            /utf-8
            /wd4100 # unreferenced formal parameter (optional; remove if strict)
        )
        # Keep /wd4100 out if we want full strictness; actually let's be strict and use [[maybe_unused]]!
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Werror
            -Wshadow
            -Wconversion
            -Wsign-conversion
        )
    endif()
endfunction()
