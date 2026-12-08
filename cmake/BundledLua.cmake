# Build Lua 5.4 into the binary. ReqPack must not depend on the distro's
# liblua SONAME (Fedora names it liblua-5.4.so, Debian liblua5.4.so.0, and
# the major version moves independently of the program).
option(REQPACK_USE_BUNDLED_LUA "Compile Lua 5.4 into ReqPack instead of linking the system library" ON)

function(reqpack_use_bundled_lua)
    if(NOT REQPACK_USE_BUNDLED_LUA)
        return()
    endif()
    if(TARGET reqpack_lua)
        set(LUA_INCLUDE_DIR "${LUA_INCLUDE_DIR}" PARENT_SCOPE)
        set(LUA_LIBRARIES reqpack_lua PARENT_SCOPE)
        return()
    endif()

    include(FetchContent)
    FetchContent_Declare(
        reqpack_lua_src
        URL https://www.lua.org/ftp/lua-5.4.7.tar.gz
        URL_HASH SHA256=9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30
    )
    FetchContent_MakeAvailable(reqpack_lua_src)

    set(_lua_src "${reqpack_lua_src_SOURCE_DIR}/src")
    set(_lua_sources
        lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c llex.c
        lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c ltable.c
        ltm.c lundump.c lvm.c lzio.c
        lauxlib.c lbaselib.c lcorolib.c ldblib.c liolib.c lmathlib.c
        loadlib.c loslib.c lstrlib.c ltablib.c lutf8lib.c linit.c
    )
    set(_lua_source_paths)
    foreach(_lua_file IN LISTS _lua_sources)
        list(APPEND _lua_source_paths "${_lua_src}/${_lua_file}")
    endforeach()

    add_library(reqpack_lua STATIC ${_lua_source_paths})
    target_include_directories(reqpack_lua PUBLIC "${_lua_src}")
    if(UNIX)
        target_compile_definitions(reqpack_lua PRIVATE LUA_USE_POSIX LUA_USE_DLOPEN)
        target_link_libraries(reqpack_lua PUBLIC ${CMAKE_DL_LIBS})
        if(NOT APPLE)
            target_link_libraries(reqpack_lua PUBLIC m)
        endif()
    endif()

    set(LUA_INCLUDE_DIR "${_lua_src}" CACHE PATH "Bundled Lua 5.4 headers" FORCE)
    set(LUA_LIBRARIES reqpack_lua CACHE STRING "Bundled static Lua 5.4" FORCE)
    set(LUA_INCLUDE_DIR "${_lua_src}" PARENT_SCOPE)
    set(LUA_LIBRARIES reqpack_lua PARENT_SCOPE)
    message(STATUS "Using bundled static Lua 5.4: ${_lua_src}")
endfunction()
