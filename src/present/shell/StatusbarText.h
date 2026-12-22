#pragma once

#include "net_binding/MessagingShellPorts.h"
#include "view/shell/StatusbarSnapshots.h"

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** The words and slots the status bar shows for what was read. */
StatusbarClusterSnapshot BuildStatusbarClusterSnapshot(bool messaging_ready,
                                                       net_binding::RelayPollHealth relay_poll_health,
                                                       bool host_running, bool has_mesh_error,
                                                       mesh::ReachabilityStatus reachability, bool help_network_enabled,
                                                       const mesh::RelayRuntimeStats& load = {});

StatusbarPopoverSnapshot BuildStatusbarPopoverSnapshot(bool messaging_ready,
                                                       net_binding::RelayPollHealth relay_poll_health,
                                                       bool host_running, const std::string& last_error,
                                                       mesh::ReachabilityStatus reachability, bool has_global_ipv6,
                                                       bool dial_back_ok, bool upnp_mapped, bool help_network_enabled,
                                                       const mesh::RelayRuntimeStats& load = {},
                                                       const net_binding::MeshTrafficView& traffic = {});

/** The same, from the facts the messaging ports read. */
StatusbarClusterSnapshot BuildStatusbarClusterSnapshot(const net_binding::StatusbarFacts& facts);
StatusbarPopoverSnapshot BuildStatusbarPopoverSnapshot(const net_binding::StatusbarFacts& facts);

/** The status bar's ports from the messaging ports: their facts built into snapshots, their buttons as they are. */
StatusbarPorts MakeStatusbarPorts(net_binding::MessagingShellPorts ports);

} // namespace pp::dude::present
