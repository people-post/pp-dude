#pragma once

#include "core/people/ContactTypes.h"
#include "mesh/types/AddressDisclosure.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace pp::dude::product {

/**
 * The device list of the account card kept for `account_id`, once one is kept (a signed account card: issued_at > 0);
 * none while only a key card (the directory's, a first message's) or nothing is known. Empty function: none kept.
 */
using KeptCardDevices = std::function<std::optional<std::vector<std::string>>(const std::string& account_id)>;

/**
 * A contact's device PeerIds that may learn our address: (a) an account card is kept for the contact's account: that
 * card's devices only (the account's signed word: a device it dropped is out, whatever the row still lists); (b) none
 * kept: the row's devices (its directory endpoints, PeerId ids and multiaddrs: core's PeerIdsFromContact); (c) a row
 * tied to no account: its own. No card is fetched for this.
 */
std::vector<std::string> ContactAudienceDevices(const pp::core::Contact& contact, const KeptCardDevices& kept);

/**
 * Every PeerId this device knows as a contact's device: each row's (Blocked ones too) and its account's kept card's.
 * Wider than the audience's devices: who is asked to introduce only as a contact (the hop policy) reads it.
 */
std::unordered_set<std::string> KnownContactDevices(const std::vector<pp::core::Contact>& contacts,
                                                    const KeptCardDevices& kept);

/** The contacts' devices as the session's other lists read them: no Blocked contact's own word adds a device. */
struct ContactDeviceSets {
  /** The relays serve these as contacts: each contact's that is not Blocked (ContactAudienceDevices). */
  std::unordered_set<std::string> admitted;
  /** The Friendly contacts' (ContactAudienceDevices): a relay there is trusted with both ends' addresses. */
  std::unordered_set<std::string> friendly;
  /** A LAN announcement from one of these is a contact's: each contact's that is not Blocked (KnownContactDevices). */
  std::unordered_set<std::string> lan;
};

ContactDeviceSets ContactDeviceSetsFor(const std::vector<pp::core::Contact>& contacts, const KeptCardDevices& kept);

/** What a call's early warm-up names for an identity (a ring, an accept). */
struct PeerWarmTargets {
  /**
   * The key the links are warmed by: the contact's account when it has one (the transport adds its kept card's
   * devices), else its device, else `identity` itself.
   */
  std::string key;
  /** The devices the DHT may be asked where they are: ContactAudienceDevices; a Blocked contact's: none. */
  std::vector<std::string> devices;
};

/**
 * `contact`: the saved contact `identity` names, if any. With none, an account's devices are its kept card's (none
 * kept: none) and any other identity is its own device.
 */
PeerWarmTargets PeerWarmTargetsFor(const std::string& identity, const std::optional<pp::core::Contact>& contact,
                                   const KeptCardDevices& kept);

/**
 * Who may learn this device's addresses, as the mesh's policy for `audience`: each saved contact's devices
 * (ContactAudienceDevices) and its other ids (account ids), and a Friendly one's again as Friendly (the tier is the
 * row's, never the card's); a Blocked contact's every known device and id as blocked, but a device another list
 * vouches for (`own_devices`, a contact's that is not Blocked by the same reading, `configured`: the PeerIds this
 * device's own configuration names, its seeds); `own_devices`, our account's other devices, as trusted as a Friendly
 * contact. A card's or a row's naming of a PeerId never overrides this device's own word or another contact's.
 */
mesh::AddressDisclosurePolicy AddressDisclosurePolicyFor(mesh::DirectAudience audience,
                                                         const std::vector<pp::core::Contact>& contacts,
                                                         const std::vector<std::string>& own_devices = {},
                                                         const KeptCardDevices& kept = {},
                                                         const std::unordered_set<std::string>& configured = {});

} // namespace pp::dude::product
