#----------------------------------------------------------------
# Generated CMake target import file for configuration "Release".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "minsa::minsa" for configuration "Release"
set_property(TARGET minsa::minsa APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(minsa::minsa PROPERTIES
  IMPORTED_LINK_DEPENDENT_LIBRARIES_RELEASE "minsa_fmod"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/libminsa.so"
  IMPORTED_SONAME_RELEASE "libminsa.so"
  )

list(APPEND _cmake_import_check_targets minsa::minsa )
list(APPEND _cmake_import_check_files_for_minsa::minsa "${_IMPORT_PREFIX}/lib/libminsa.so" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
