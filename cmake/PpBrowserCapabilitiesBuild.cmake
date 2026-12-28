# What a build of capabilities without the app adds for this tree's own (cmake/PpBrowserCapabilities.cmake), once
# pp-cpp-core's cmake/PpCapabilitiesRoot.cmake knows which it builds (PP_CAPABILITIES_BUILT): pp-cpp-amp and pp-cpp-mesh
# for the capabilities on the mesh (pp-cpp-core added both until its v3.0.0; their modules are this tree's own,
# cmake/PpCppAmp.cmake and cmake/PpCppMesh.cmake), this tree's vendored code, pp-cpp-ui's SDL3 for media's devices
# (Opus is pp-cpp-third-party's, added by pp-cpp-media).
# Core's root has added pp-cpp-common, pp-cpp-crypto and pp-cpp-mesh-types by then.
set(_pp_browser_on_the_mesh FALSE)
foreach(_pp_cap delivery live messaging calls broadcast)
  if(_pp_cap IN_LIST PP_CAPABILITIES_BUILT)
    set(_pp_browser_on_the_mesh TRUE)
  endif()
endforeach()
if(_pp_browser_on_the_mesh)
  include(PpCppAmp)
  include(PpCppMesh)
endif()
include(dependencies)
if(NOT PP_HEADLESS AND "media" IN_LIST PP_CAPABILITIES_BUILT)
  include(PpCppUi) # SDL3 for media's devices
endif()
