# pp-dude's pin list: every people-post library this tree builds against, at one release tag each, in one place
# (projects/capability-repos CR012; DESIGN rule 4: the app owns the version set). Both apps built here read it:
# pp-browser and pp-node (the column says which needs which). A repo with its own apps (a capabilities repo,
# pp-ledger-apps) keeps a list of its own beside a copy of cmake/PpFetchPin.cmake.
#
# Bump a pin here, and only here. -D<PREFIX>_GIT_TAG=… overrides one tag for a build, -D<PREFIX>_SOURCE_DIR=… one
# library's source, -DPP_SIBLINGS_DIR=.. all of them (docs/ops/BUILD.md § Pins and sibling builds). The cmake/Pp<Lib>.cmake
# files add each library with its options; they hold no tags. During release 1's freeze the pins stay as they are
# (projects/release-compatibility PHASES P1).

include_guard(GLOBAL)
include(PpFetchPin)

#      repo               tag                  used by
pp_pin(pp-cpp-common      TAG v1.11.0)         # both: the runtime, JSON, logging, public addresses
pp_pin(pp-cpp-crypto      TAG v2.1.0)          # both: sodium, ML-KEM / ML-DSA, BoringSSL (namespace pp::crypto)
pp_pin(pp-cpp-mesh-types  TAG v2.5.0)          # both: the mesh's vocabulary (pp-cpp-core's cmake/PpCppMeshTypes.cmake)
pp_pin(pp-cpp-amp         TAG v9.7.0)          # both: the Amp links (cmake/PpCppAmp.cmake)
pp_pin(pp-cpp-mesh        TAG v13.8.0)         # both: the mesh host, its services, a call's live paths (PpCppMesh)
pp_pin(pp-cpp-core        TAG v6.6.1)          # both: base, product, people, payment, net (cmake/PpCore.cmake)
pp_pin(pp-cpp-comms       TAG v0.17.1)         # pp-browser: the comms modules, messaging to calls (cmake/PpCppComms.cmake)
pp_pin(pp-node            TAG lib-v2.7.0)      # pp-node's library (include/node/, pp::node), pp-node RELEASE.md § Library tags
pp_pin(pp-cpp-ui          TAG v0.9.0)          # pp-browser (GUI configures): the UI engine
pp_pin(pp-cpp-sdl         TAG v1.0.0)          # pp-browser (GUI configures): SDL3, SDL3_image (CS022)
pp_pin(pp-cpp-third-party TAG v1.1.0)          # both: SQLite, zlib, googletest (CS020)
pp_pin(pp-ledger          TAG lib-v2.2.0)      # pp-node: the ledger role, pp-ledger's library (pp::ledger), RL013
pp_pin(pp-specs           TAG v1.3.0)          # tests (both): the shared contracts' frozen vectors (cmake/PpSpecs.cmake)
