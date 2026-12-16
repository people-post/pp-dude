# social — module docs

Public posts (signed, hash-chained author logs); above people, never above messaging (CR009). The content store it used to hold is pp-cpp-comms' [content](https://github.com/people-post/pp-cpp-comms/blob/main/modules/content/docs/README.md) module's since CR029.

**Paths:** this folder ([`modules/social/`](../)); includes read `"social/…"`, namespace `pp::social`. Its targets (`pp_social`, `pp_social_testing`) are in [`CMakeLists.txt`](../CMakeLists.txt); its tests carry the CTest label `capability:social`.

**Below it:** people and the base ([capability-repos DESIGN § Target](../../../projects/capability-repos/DESIGN.md#target), [SRC_LAYOUT § Dependency order](../../../docs/architecture/SRC_LAYOUT.md#dependency-order)).

## Docs about it

- Vectors: pp-specs `vectors/post_vectors.json` (at the tag `cmake/PpPins.cmake` pins; [pp-specs](https://github.com/people-post/pp-specs/blob/main/vectors/README.md))
- Projects: [social-posts](../../../projects/social-posts/)
- Decisions: [CR009](../../../projects/capability-repos/DECISIONS.md#cr009--posts-and-content-are-one-capability-below-messaging), [CR022](../../../projects/capability-repos/DECISIONS.md#cr022--capabilities-move-into-capabilitiesname-before-any-repo-split), [CR024](../../../projects/capability-repos/DECISIONS.md#cr024--capabilities-own-ideas-the-app-owns-the-database)

This folder holds the module's own docs and leaves with its code when the module leaves this repository ([CR025](../../../projects/capability-repos/DECISIONS.md#cr025--documentation-lives-with-what-it-describes-pp-specs-public-holds-shared-contracts-vectors-and-cross-repo-programs), [CR005](../../../projects/capability-repos/DECISIONS.md#cr005--move-a-capability-only-when-a-second-app-needs-it)). The contracts and projects above stay where they are until then; shared ones go to pp-specs after release 1.
