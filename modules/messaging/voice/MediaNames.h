#pragma once
// Media is still the app's (namespace pbr) until it moves with the realtime plane (capability-repos CR030): voice's
// files that read it bring its names in. Its target keeps the app's bridge forced in (pp_dude_module_reads_pbr).
namespace pbr {}
namespace pp::messaging {
using namespace ::pbr;
} // namespace pp::messaging
