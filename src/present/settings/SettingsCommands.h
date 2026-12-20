#pragma once

#include "core/base/Secret.h"

#include "i18n/LocalizationService.h"
#include "platform/LocalNetworkAccess.h"
#include "platform/PickedFileLease.h"
#include "platform/ProfileIconImagePrep.h"
#include "core/people/ProfileIdentityView.h"
#include "config/SessionStore.h"
#include "core/net/BlobQuota.h"
#include "core/net/ClientCompat.h"
#include "messaging/hub/ConversationsFacade.h" // NodeRelayPayment, RelayOffer: a node relay's payment calls
#include "common/Error.h"
#include "present/document/Document.h"
#include "present/settings/SettingsPortsViews.h"
#include "present/settings/StorageManagerPorts.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** Input for register / renew — not the full Me form bag. */
struct RegisterIdentityArgs {
  /** Empty = leave the stored identity nickname unchanged. */
  std::string nickname;
};

/**
 * Settings ports. Declared here (consumer); Application fills implementations.
 * Not a singleton. No BindMessaging / held service pointers — clear via BindCommands({}).
 */
struct SettingsCommands {
  std::function<ProfileIdentityView()> load_profile_identity;
  std::function<Roe<void>(const std::string& nickname)> save_profile_nickname;
  std::function<void(std::function<void(std::vector<std::string> paths)> on_picked)> pick_profile_icon_image;
  /** Shows the profile photo (the file at `path`) in the picture viewer, titled `name` (the nickname, or empty). */
  std::function<void(const std::string& path, const std::string& name)> open_profile_photo;
  /** Prepares `path` (with the crop page's choice, or the centred square without) and uploads it. Worker thread. */
  std::function<Roe<void>(const std::string& path, std::optional<ProfileIconCrop> crop)> upload_profile_icon_file;
  /**
   * Opens the crop page over `file`. The page holds the lease until it closes. "Done" locks the page and calls
   * `commit(crop, reply)`; the caller answers `reply.finished(true)` when the photo is up (the page closes) or
   * `finished(false)` for any failure, a refused PIN included (the page unlocks and stays). Unset: no crop page.
   */
  std::function<void(std::shared_ptr<PickedFileLease> file,
                     std::function<void(ProfileIconCrop crop, AvatarCropReply reply)> commit)>
      open_avatar_crop;
  std::function<Roe<void>()> clear_profile_icon;
  std::function<Roe<BlobQuotaRecoveryPlan>(const Error& quota_error)> plan_relay_quota_recovery;
  BlobQuotaFreeSlot delete_relay_file;
  /** CAS library (P3): filter all|private|public|cache. */
  std::function<Roe<std::vector<CasLibraryItemView>>(std::string filter)> list_cas_library;
  std::function<Roe<void>(const std::string& private_content_id_hex)> share_cas_publicly;
  std::function<Roe<void>(const std::string& public_content_id_hex)> unpublish_cas;
  /** P4: fetch public tip from peer_account_id into public Cache. */
  /** Asynchronous (a mesh fetch): `on_done` runs on UI. */
  std::function<void(const std::string& tip, const std::string& peer_account_id,
                     std::function<void(Roe<void>)> on_done)>
      fetch_cas_public_tip;
  /**
   * Asynchronous (two HTTP requests off the UI thread): `done` runs on UI with the outcome, once, unless a messaging
   * teardown drops the work in flight (SettingsProfileActions::OnMessagingTornDown covers that).
   */
  std::function<void(const RegisterIdentityArgs& args, std::function<void(Roe<void>)> done)> register_identity;
  std::function<Roe<void>()> rotate_brief_llm_key;
  std::function<Roe<void>(int older_than_days)> clear_undelivered_older_than;
  std::function<void(bool try_upnp)> run_reachability_probe;
  /** The "connect directly on the same Wi-Fi" switch: saves the preference and opens or closes LAN discovery at once. */
  /** Saves the same-Wi-Fi switch and applies it; false when nothing was applied (the save failed, or turning it on without an account). */
  std::function<bool(bool enabled)> set_lan_discovery;
  /**
   * Asks the system whether PP may use the local network (iOS: its Local Network permission; the first ask raises the
   * system alert); `done` once, on the UI thread. Unset: not asked. Elsewhere the answer is Granted.
   */
  std::function<void(std::function<void(LocalNetworkAccess)> done)> probe_local_network;
  /** Opens PP's page in the system Settings; false when there is none. */
  std::function<bool()> open_app_settings;
  std::function<void()> try_upnp_port_mapping;
  /** Wipe profile data and reinit hub/secrets — app owns that lifecycle. */
  std::function<Roe<void>()> reset_active_profile;
  /** Wipe the profile's chat data only (account, keys, contacts, settings stay) — app owns that lifecycle. */
  std::function<Roe<void>()> reset_chat_data;
  /** Whether the saved backend differs from the running one (push is unbound from the running backend meanwhile). */
  std::function<void(bool pending)> set_backend_switch_pending;
  /** Display label for a language pref (`system` or BCP-47 tag). App → LocalizationService. */
  std::function<std::string(const std::string& language_pref)> language_display_label;
  std::function<std::vector<LocaleInfo>()> available_locales;
  /** Live-apply appearance (`system` / `light` / `dark`). App → Theme. */
  std::function<void(const std::string& appearance_pref)> apply_appearance;

  /** Live SessionStore for section Flush / Reset (app owns lifetime). */
  std::function<SessionStore&()> session_store;
  std::function<Roe<void>()> reload_from_disk;

  /** Messaging status without holding ConversationsHub*. */
  std::function<bool()> messaging_ready;
  /** Amp mesh attached (async after messaging_ready). Node connection card uses this. */
  std::function<bool()> mesh_ready;
  std::function<std::string()> last_mesh_error;
  /** Runtime Amp listen multiaddr (empty when mesh is down). */
  std::function<std::string()> amp_listen_multiaddr;
  std::function<SettingsReachabilityView()> load_reachability;

  std::function<PinProtectionView()> load_pin_protection;
  /** Change the profile PIN via the app-owned vault (caller ensures unlocked first). */
  std::function<Roe<void>(const SecretText& current_pin, const SecretText& new_pin)> change_pin;
  /** The PIN switched between the app default and a custom one (`is_default` is the new state). */
  std::function<void(bool is_default)> on_pin_mode_changed;
  /** The platform keeps the PIN grace window (#21: a secure store); false hides Security's "Ask for PIN again" row. */
  std::function<bool()> grace_supported;
  /**
   * The grace window's length was changed and saved (0 / 5 / 15 / 60 minutes): 0 forgets the window now, any other
   * value restarts it at that length (only where one is open; it never opens a new one).
   */
  std::function<void(int minutes)> set_grace_minutes;
  // --- Face / fingerprint unlock (at-rest A014, DEV/PLAN-pin-gate-redesign.md C) ---
  /**
   * The device's sensor with something enrolled, where the secure store can hold the entry: "face", "touch" or
   * "fingerprint"; "" (or unset) when there is none — Security's switch does not show.
   */
  std::function<std::string()> biometric_kind;
  /** The switch's state (ProfileSecretsEngine::BiometricEnabled). */
  std::function<bool()> biometric_enabled;
  /** Opens the vault with `pin` on the side and seals its DEK for face / fingerprint unlock. Argon2: off the UI thread. */
  std::function<Roe<void>(const SecretText& pin)> enable_biometric;
  /** Deletes both pieces; no PIN (off only makes the profile safer). */
  std::function<void()> disable_biometric;
  /**
   * Me → Security → Link a new device (multi-device M027), on the main device: the 4 digits of the new device's code
   * as scanned or pasted (an error when it is not one, or this device may not link one). Blocks: a worker.
   */
  std::function<Roe<std::string>(const std::string& offer)> link_offer_code;
  /** Once the person saw the same digits on both: the reply sealing the account's seed to that code. Blocks: a worker. */
  std::function<Roe<std::vector<uint8_t>>(const std::string& offer)> seal_link_reply;
  /** The in-app camera reads the new device's code: `done(text)` once, on the UI thread (nothing when cancelled). */
  std::function<void(std::function<void(std::string text)> done)> scan_link_offer;
  /** A camera is listed, so "Scan" can work (nothing is opened to find out). Unset: assumed yes. */
  std::function<bool()> can_scan_link_offer;
  /** The reply code full screen (`on_closed`: the person closed it, not close_qr_full). */
  std::function<void(const std::string& qr_svg, const std::string& digits, std::function<void()> on_closed)>
      open_qr_full;
  std::function<void()> close_qr_full;
  /** The recovery phrase once `pin` opens the vault (M023); nullopt for an account without one. */
  std::function<Roe<std::optional<SecretText>>(const SecretText& pin)> recovery_phrase;
  /** Whether `pin` opens the vault again (linking a device asks it first); works on accounts without a phrase. */
  std::function<Roe<void>(const SecretText& pin)> verify_pin;
  /** Whether the account has a recovery phrase (vault unlocked). */
  std::function<bool()> has_recovery_phrase;
  /** The account's state as a saved copy's text (an exported locker file, M023 §6 amendment). */
  std::function<Roe<std::string>()> export_account_copy;
  /** The account's devices (M021 d4): the main device first; whether this one is signed out. */
  std::function<Roe<OwnDevicesView>()> own_devices;
  /**
   * Name a device of the account: this one, or — on the main device — another on the list. An empty name is a cancel
   * (Ok, nothing written). Blocking (the locker table is kept at once; publishing follows in the background).
   */
  std::function<Roe<void>(const std::string& peer_id, const std::string& name)> rename_device;
  /** On the main device: take another device off the account (it stops working until linked again). */
  std::function<Roe<void>(const std::string& peer_id)> remove_own_device;
  /** On the main device: make another device the main one (this one can then no longer add or remove devices). */
  std::function<Roe<void>(const std::string& peer_id)> make_main_device;
  /**
   * No list of ours found on our relays (OwnListPending::NotFound): this device starts a new one as the main device;
   * the account's other devices are signed out. A worker.
   */
  std::function<Roe<void>()> start_new_device_list;
  /** Runs `changed` (on any thread) whenever the device list or where getting it back stands changes; null stops. */
  std::function<void(std::function<void()> changed)> watch_own_devices;
  /** Me → My relays (multi-relay R3, MR006): ours, preferred first, each with its state. */
  std::function<Roe<MyRelaysView>()> my_relays;
  /**
   * Adds the relay the user pasted: its relay link (MR008; it must answer, and answer to the link's PeerId: HTTP, a
   * worker). An error says why (MyRelaysFailureText).
   */
  std::function<Roe<void>(const std::string& typed)> add_my_relay;
  /** Removes a relay of ours (not the preferred one); a worker. */
  std::function<Roe<void>(const std::string& origin)> remove_my_relay;
  /** Makes a relay of ours the preferred one; a worker. */
  std::function<Roe<void>(const std::string& origin)> make_relay_preferred;
  /** Runs `changed` (on any thread) whenever the list or a relay's state changes; null stops. */
  std::function<void(std::function<void()> changed)> watch_my_relays;
  /**
   * Scans a QR code and hands its text back (on the UI thread; nothing when cancelled): Add relay… takes a relay link
   * from a QR code (MR008) as it takes a pasted one. Null: no camera scan in this build.
   */
  std::function<void(std::function<void(std::string text)> done)> scan_relay_link;
  /**
   * My relays' Your nodes (own-node-screens on1, node-relay NR4): our node relays, each with its state and, on ours, who
   * is invited; the delivery choice. Changes to them are our-relays changes too (watch_my_relays). Blocks: a worker.
   */
  std::function<Roe<NodeRelaysView>()> node_relays;
  /**
   * Adds the node relay a `pp-relay-v1:` link in `text` names: checked over Amp, then registered with (ours, or one we
   * hold its owner's invite to). Blocks: a worker. An error says why (MyRelaysFailureText).
   */
  std::function<Roe<void>(const std::string& text)> add_node_relay;
  /**
   * Claims the new node whose claim code (`pp-node-claim-v1:`) is in `text`, then adds it as ours (own-node-screens
   * ON007, NodeClaimFlow). Blocks: a worker. An error says why (NodeClaimFailureText). Null: no claim in this build.
   */
  std::function<Roe<void>(const std::string& text)> claim_node;
  /** Removes a node relay of ours (`relay:…`); one we own revokes its invites. A worker. */
  std::function<Roe<void>(const std::string& relay_id)> remove_node_relay;
  /** How contacts deliver to us: to every relay (`all`), else to the first that takes it. A worker. */
  std::function<Roe<void>(bool all)> set_relay_delivery_all;
  /** Ends every invite of ours to `account_id` (`delete_mail`: their mail waiting there goes too). A worker. */
  std::function<Roe<void>(const std::string& account_id, bool delete_mail)> revoke_relay_invites;
  /**
   * Invite… on a node of ours (own-node-screens on4, NR008): the people picker over the saved contacts who can be invited
   * (with an Account ID, not blocked, not us or PP support), in the contacts page's order, with up to `max` ticked. The
   * words are the caller's. `done` gets the ticked ones' Account IDs on the UI thread once the picker closed; nothing
   * when it is cancelled. False (and no picker): nobody can be invited. Null: no picker in this build (no Invite…).
   */
  std::function<bool(const std::string& title, const std::string& button, const std::string& limit, size_t max,
                     std::function<void(std::vector<std::string> account_ids)> done)>
      choose_relay_invitees;
  /** Invites `account_id` to our node relay `relay_id` (NR008): they get it as a notice in our chat. A worker. */
  std::function<Roe<void>(const std::string& account_id, const std::string& relay_id)> invite_to_node_relay;
  /** Takes the invite to `relay_id`: the relay is checked over Amp and added, as a link is. A worker. */
  std::function<Roe<void>(const std::string& relay_id)> accept_relay_invite;
  /** Lets the invite to `relay_id` go (nothing is added). A worker. */
  std::function<Roe<void>(const std::string& relay_id)> decline_relay_invite;
  /**
   * Paying a node relay (pp-specs PAYMENT.md; first-loop FL003, FL011). The offers relay `relay_id` serves (ours, a
   * friend's, or one we are invited to), checked under its owner's key, with what the relay says of itself: the ledger
   * networks it reads, its limits and its provider's end notice (NODE_RELAY_RECORDS.md). A worker.
   */
  std::function<Roe<RelayOffersAnswer>(const std::string& relay_id)> node_relay_offers;
  /**
   * Our relay's new offer to friends: `terms` (limits, price a month) with `pay_to` where a price is paid; the hub
   * signs it as of now and sends it. The relay's refusal is the outcome, with why and, for limits above its own, its
   * limits. A worker.
   */
  std::function<Roe<RelayOfferSetResult>(const std::string& relay_id, const RelayOffer& terms,
                                         const std::optional<RelayPayTo>& pay_to)>
      set_node_relay_offer;
  /**
   * On a friend's relay, or one we are invited to: a quote for `periods` (1 to 12) months, or with 0 the status of our
   * newest; each checked against the owner's offer, with the payment request text when something is left to pay. A
   * worker.
   */
  std::function<Roe<NodeRelayPayment>(const std::string& relay_id, uint64_t periods)> node_relay_pay;

  /** Current app Support discovery (enabled + account_id); nullopt when off/unavailable. */
  std::function<std::optional<ClientCompatSupport>()> load_support_discovery;
  /** Ensure PP Support contact + open Direct e2e_public chat; `prefilled_text` (may be empty) goes in the composer, unsent. */
  std::function<Roe<void>(const std::string& prefilled_text)> open_support_chat;
  /** Opens the PP 客服 chat and sends `question` in it, as if typed (a settings "?"; the answer comes in that chat). */
  std::function<Roe<void>(const std::string& question)> ask_support;
  /**
   * Phones: the half-screen sheet opens over the setting on the PP 客服 chat and asks `question` there
   * (DEV/PLAN-help-to-support-panel.md). False when there is no sheet (the desktop, a full-screen iPad): the "?" then
   * asks PP 客服 in its chat page (ask_support) as before.
   */
  std::function<bool(const std::string& question)> ask_support_panel;
  /** How many saved contacts this device blocked (Security's "Blocked" row). */
  std::function<int()> blocked_count;
  /** Phones: the list of blocked people, pushed over Settings (each with Unblock). */
  std::function<void()> open_blocked_people;
  /** A file on a page of its own, pushed over what shows (Help → Open-source licences: one component's text). */
  std::function<void(Document document)> open_document;
  /** Me → Storage → Manage storage. */
  StorageManagerPorts storage;
};

} // namespace pp::dude::present
