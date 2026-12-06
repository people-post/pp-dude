# A module under modules/<name>/ (pp-specs cpp-source-layout CS001/CS006; capability-repos CR030 step 3): its include
# root is modules/ ("<name>/…", namespace pp::<name>), and its targets get no forced compat/common/PbrCompat.h — the
# module reads core's names and the modules below it through its own <name>/types/Names.h, so it builds without the
# app's bridge. Use it in place of pp_browser_capability() in a module's CMakeLists.txt; the pp_browser_add_* helpers
# then publish modules/ as the include root.
include_guard(GLOBAL)
include(PpBrowserCapability)

macro(pp_dude_module name)
  set(PP_CAPABILITY ${name})
  get_filename_component(PP_CAPABILITY_SRC "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
  set(PP_MODULE ${name})
endmacro()

# A module target that still reads a capability not moved yet (namespace pbr; CR030: media moves with the realtime
# plane): it gets the app's bridge forced in, as the capabilities' targets do. Transitional, one target per use.
function(pp_dude_module_reads_pbr target)
  set(_pp_pbr_compat "${PP_APP_ROOT}/compat/common/PbrCompat.h")
  if(MSVC)
    target_compile_options(${target} PRIVATE "/FI${_pp_pbr_compat}")
  else()
    target_compile_options(${target} PRIVATE "-include" "${_pp_pbr_compat}")
  endif()
endfunction()
