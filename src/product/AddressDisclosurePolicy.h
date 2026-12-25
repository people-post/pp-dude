#pragma once

#include "core/people/ContactPeerSets.h"
#include "mesh/types/AddressDisclosure.h"

#include <string>
#include <utility>
#include <vector>

namespace pp::dude::product {

/**
 * Who may learn this device's addresses, as the mesh's policy for `audience`: the address book's sets (core's
 * BuildContactDisclosureSets: saved, Friendly and Blocked contacts' PeerIds and account ids), with `own_devices`, our
 * account's other devices, as trusted as a Friendly contact.
 */
inline mesh::AddressDisclosurePolicy AddressDisclosurePolicyFor(const mesh::DirectAudience audience,
                                                                const std::vector<pp::core::Contact>& contacts,
                                                                const std::vector<std::string>& own_devices = {}) {
  pp::core::ContactDisclosureSets sets = pp::core::BuildContactDisclosureSets(contacts, own_devices);
  mesh::AddressDisclosurePolicy policy;
  policy.audience = audience;
  policy.contacts = std::move(sets.contacts);
  policy.friendly = std::move(sets.friendly);
  policy.blocked = std::move(sets.blocked);
  return policy;
}

} // namespace pp::dude::product
