# A module under modules/<name>/ (pp-specs cpp-source-layout CS001/CS006; docs/architecture/SRC_LAYOUT.md): its include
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
