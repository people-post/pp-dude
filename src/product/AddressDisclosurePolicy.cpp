#include "product/AddressDisclosurePolicy.h"

#include "core/people/ContactIdentity.h"

#include <utility>

namespace pp::dude::product {

namespace {

std::optional<std::vector<std::string>> KeptDevicesOf(const pp::core::Contact& contact, const KeptCardDevices& kept) {
  if (!kept) {
    return std::nullopt;
  }
  const std::optional<std::string> account = pp::core::ContactAccountId(contact);
  return account ? kept(*account) : std::nullopt;
}

/** The contact's ids that name no device (its account ids and the like): a device id goes by the device rule. */
std::vector<std::string> OtherIds(const pp::core::Contact& contact) {
  std::vector<std::string> out;
  for (const pp::core::ContactId& id : contact.ids) {
    if (id.kind != pp::core::ContactIdKind::PeerId) {
      out.push_back(id.value);
    }
  }
  return out;
}

/**
 * The devices a Blocked contact's block names: on this device's own word or on proof, never on a statement. An account's
 * devices that proved they are its (`proven`, its kept card's); a row tied to no account: the PeerId it is, which is
 * what the person blocked. Nothing a row's endpoints, addresses or other ids state.
 */
std::vector<std::string> BlockedDevicesOf(const pp::core::Contact& contact, const KeptCardDevices& proven) {
  if (const std::optional<std::string> account = pp::core::ContactAccountId(contact)) {
    return proven ? proven(*account).value_or(std::vector<std::string>{}) : std::vector<std::string>{};
  }
  return {pp::core::PrimaryIdOfKind(contact, pp::core::ContactIdKind::PeerId)};
}

} // namespace

std::vector<std::string> ContactAudienceDevices(const pp::core::Contact& contact, const KeptCardDevices& kept) {
  if (std::optional<std::vector<std::string>> card = KeptDevicesOf(contact, kept)) {
    return std::move(*card);
  }
  return pp::core::PeerIdsFromContact(contact);
}

std::unordered_set<std::string> KnownContactDevices(const std::vector<pp::core::Contact>& contacts,
                                                    const KeptCardDevices& kept) {
  std::unordered_set<std::string> out;
  for (const pp::core::Contact& contact : contacts) {
    for (std::string& peer_id : pp::core::PeerIdsFromContact(contact)) {
      out.insert(std::move(peer_id));
    }
    if (std::optional<std::vector<std::string>> card = KeptDevicesOf(contact, kept)) {
      for (std::string& peer_id : *card) {
        out.insert(std::move(peer_id));
      }
    }
  }
  out.erase("");
  return out;
}

ContactDeviceSets ContactDeviceSetsFor(const std::vector<pp::core::Contact>& contacts, const KeptCardDevices& kept) {
  ContactDeviceSets sets;
  for (const pp::core::Contact& contact : contacts) {
    if (contact.trust == pp::core::TrustLevel::Blocked) {
      continue;
    }
    for (const std::string& peer_id : ContactAudienceDevices(contact, kept)) {
      sets.admitted.insert(peer_id);
      if (contact.trust == pp::core::TrustLevel::Friendly) {
        sets.friendly.insert(peer_id);
      }
    }
    sets.lan.merge(KnownContactDevices({contact}, kept));
  }
  sets.admitted.erase("");
  sets.friendly.erase("");
  return sets;
}

PeerWarmTargets PeerWarmTargetsFor(const std::string& identity, const std::optional<pp::core::Contact>& contact,
                                   const KeptCardDevices& kept) {
  PeerWarmTargets targets;
  if (!contact) {
    targets.key = identity;
    if (!pp::core::IsAccountIdentityValue(identity)) {
      targets.devices = {identity};
    } else if (kept) {
      targets.devices = kept(identity).value_or(std::vector<std::string>{});
    }
  } else {
    targets.key = pp::core::ContactAccountId(*contact).value_or(pp::core::PeerIdFromContact(*contact));
    if (targets.key.empty()) {
      targets.key = identity;
    }
    if (contact->trust != pp::core::TrustLevel::Blocked) {
      targets.devices = ContactAudienceDevices(*contact, kept);
    }
  }
  std::erase(targets.devices, std::string{});
  return targets;
}

mesh::AddressDisclosurePolicy AddressDisclosurePolicyFor(const mesh::DirectAudience audience,
                                                         const std::vector<pp::core::Contact>& contacts,
                                                         const std::vector<std::string>& own_devices,
                                                         const KeptCardDevices& kept,
                                                         const std::unordered_set<std::string>& configured,
                                                         const KeptCardDevices& proven) {
  mesh::AddressDisclosurePolicy policy;
  policy.audience = audience;
  // Who another list vouches for: our own devices, a contact's that is not Blocked, our configuration's.
  std::unordered_set<std::string> vouched = configured;
  for (const std::string& peer_id : own_devices) {
    if (!peer_id.empty()) {
      policy.contacts.insert(peer_id);
      policy.friendly.insert(peer_id);
      vouched.insert(peer_id);
    }
  }
  for (const pp::core::Contact& contact : contacts) {
    if (contact.trust != pp::core::TrustLevel::Blocked) {
      for (std::string& peer_id : ContactAudienceDevices(contact, kept)) {
        vouched.insert(std::move(peer_id));
      }
    }
  }
  for (const pp::core::Contact& contact : contacts) {
    std::vector<std::string> keys = OtherIds(contact);
    if (contact.trust == pp::core::TrustLevel::Blocked) {
      // Never told: its ids, and the devices its block names, but one another list vouches for.
      for (const std::string& peer_id : BlockedDevicesOf(contact, proven)) {
        if (!vouched.contains(peer_id)) {
          keys.push_back(peer_id);
        }
      }
      for (const std::string& key : keys) {
        if (!key.empty()) {
          policy.blocked.insert(key);
        }
      }
      continue;
    }
    for (std::string& peer_id : ContactAudienceDevices(contact, kept)) {
      keys.push_back(std::move(peer_id));
    }
    for (const std::string& key : keys) {
      if (key.empty()) {
        continue;
      }
      policy.contacts.insert(key);
      if (contact.trust == pp::core::TrustLevel::Friendly) {
        policy.friendly.insert(key);
      }
    }
  }
  return policy;
}

} // namespace pp::dude::product
