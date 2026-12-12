# Included by CMakeLists.txt when building against MSYS2's static Qt
# (bin\package.ps1), to make one .exe that needs no DLLs beside it.
#
# That Qt's CMake files name some of the libraries it uses (FreeType,
# HarfBuzz, libpng, zlib...) by their DLL import libraries, or by the DLL
# itself, so the exe would still need those DLLs. Point every such reference
# at the static archive MSYS2 keeps beside it, then add what those archives
# need in turn.

function(_static_windows_archive path out)
  set(result "${path}")
  if(path MATCHES "^(.*)/lib/lib([^/]+)\\.dll\\.a$")
    if(EXISTS "${CMAKE_MATCH_1}/lib/lib${CMAKE_MATCH_2}.a")
      set(result "${CMAKE_MATCH_1}/lib/lib${CMAKE_MATCH_2}.a")
    endif()
  elseif(path MATCHES "^(.*)/bin/lib([^/]+)-[0-9]+\\.dll$")
    get_filename_component(prefix "${CMAKE_MATCH_1}" REALPATH)
    if(EXISTS "${prefix}/lib/lib${CMAKE_MATCH_2}.a")
      set(result "${prefix}/lib/lib${CMAKE_MATCH_2}.a")
    endif()
  endif()
  set(${out} "${result}" PARENT_SCOPE)
endfunction()

function(static_windows_executable target)
  get_property(imported DIRECTORY PROPERTY IMPORTED_TARGETS)
  foreach(t IN LISTS imported)
    get_target_property(type ${t} TYPE)
    get_target_property(links ${t} INTERFACE_LINK_LIBRARIES)
    if(links)
      set(mapped "")
      foreach(item IN LISTS links)
        _static_windows_archive("${item}" item)
        list(APPEND mapped "${item}")
      endforeach()
      set_target_properties(${t} PROPERTIES INTERFACE_LINK_LIBRARIES "${mapped}")
    endif()
    if(NOT type STREQUAL "INTERFACE_LIBRARY")
      foreach(prop IMPORTED_LOCATION IMPORTED_LOCATION_RELEASE IMPORTED_LOCATION_NOCONFIG
                   IMPORTED_IMPLIB IMPORTED_IMPLIB_RELEASE IMPORTED_IMPLIB_NOCONFIG)
        get_target_property(value ${t} ${prop})
        if(value)
          _static_windows_archive("${value}" archive)
          if(NOT archive STREQUAL value)
            set_target_properties(${t} PROPERTIES ${prop} "${archive}")
            # A DLL target links by its import library: make that the archive.
            if(prop MATCHES "^IMPORTED_LOCATION")
              string(REPLACE "LOCATION" "IMPLIB" implib ${prop})
              set_target_properties(${t} PROPERTIES ${implib} "${archive}")
            endif()
          endif()
        endif()
      endforeach()
    endif()
  endforeach()

  # What the static FreeType, HarfBuzz (with GLib) and the rest need, from
  # their pkg-config --static, at the very end of the link line where every
  # library before can use them; grouped, since FreeType and HarfBuzz call
  # each other. -static takes the C++ and MinGW runtimes in too.
  set(CMAKE_CXX_STANDARD_LIBRARIES
      "-Wl,--start-group -lfreetype -lharfbuzz -lgraphite2 -lglib-2.0 -lintl -liconv -lpcre2-8 -lpcre2-16 -lpng16 -lbz2 -lbrotlidec -lbrotlicommon -lz -lzstd -lb2 -Wl,--end-group -lusp10 -lgdi32 -lrpcrt4 -luser32 -ldwrite -lws2_32 -lole32 -lwinmm -lshlwapi -luuid -lcrypt32 -lbcrypt -latomic ${CMAKE_CXX_STANDARD_LIBRARIES}"
      PARENT_SCOPE)
  target_link_options(${target} PRIVATE -static)
endfunction()
