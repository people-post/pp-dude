include(PpBrowserDomain)

# Domain modules: capabilities composed from lib peers that features share (docs/architecture/
# SRC_LAYOUT.md). Acyclic, in this order: a module may use only the ones above it
# (scripts/check/check_domain_includes.sh). Each names what it links (no pp_base). They all live in
# capability folders now (capabilities/<name>/src/domain/, CR022); this keeps the app's aggregate.

set(_pp_domain_modules
  pp_core_net_registration
  pp_node_hosting
  pp_live_transport
)
if(NOT PP_HEADLESS)
  list(APPEND _pp_domain_modules pp_core_people_peers pp_messaging_attachments pp_delivery)
endif()

# Aggregate for this build's domain modules (mirrors pp_lib).
add_library(pp_domain INTERFACE)
target_link_libraries(pp_domain INTERFACE ${_pp_domain_modules})
unset(_pp_domain_modules)
