# The pricing capability (projects/capability-repos CR020, CR022): initiation pricing and payment promises — what
# contacting someone costs, for messages and calls alike. Its src/ mirrors the tree it came from ("lib/pricing/…").
# It uses delivery and what is below it.
pp_browser_capability(pricing)

# Built with the app only (no headless build uses it yet); its stores are JSON files in the profile.
if(NOT PP_HEADLESS)
  add_subdirectory(src/lib/pricing)
endif()
