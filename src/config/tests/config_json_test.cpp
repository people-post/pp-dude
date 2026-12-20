#include "core/crypto/CryptoConstants.h"
#include "config/ConfigJson.h"
#include "common/ValueJson.h"
#include "platform/ICredentialStore.h"

#include <gtest/gtest.h>
#include "config/types/Names.h"

// Keys from before a rename (`mcp`, `libp2p`) are not read: pre-release, no leftover config is carried over.
TEST(ConfigJsonTest, ParsesTheCurrentKeysOnly) {
  auto old_keys = pp::dude::config::TryParseObject(R"({
    "mcp": { "url": "https://old.example/mcp" },
    "libp2p": { "mesh_publish": true },
    "mcp_servers": [
      { "id": "custom-a", "url": "https://custom.example/mcp" }
    ]
  })");
  ASSERT_TRUE(old_keys.has_value());

  pp::dude::config::AppConfig config;
  const pp::dude::config::AppConfig untouched = config;
  pp::dude::config::AppConfigFromObject(*old_keys, config);
  EXPECT_EQ(config.promoted_mcp.url, untouched.promoted_mcp.url);
  EXPECT_EQ(config.mesh.mesh_publish, untouched.mesh.mesh_publish);
  ASSERT_EQ(config.mcp_servers.size(), 1u);
  EXPECT_EQ(config.mcp_servers[0].id, "custom-a");

  auto modern = pp::dude::config::TryParseObject(R"({
    "promoted_mcp": { "url": "https://promoted.example/mcp" },
    "mcp_servers": [
      { "id": "b", "command": "mock", "enabled": true }
    ],
    "relay": { "base_url": "https://relay.example" },
    "directory": { "base_url": "" },
    "registration": { "base_url": "" }
  })");
  ASSERT_TRUE(modern.has_value());

  pp::dude::config::AppConfigFromObject(*modern, config);
  EXPECT_EQ(config.promoted_mcp.url, "https://promoted.example/mcp");
  ASSERT_EQ(config.mcp_servers.size(), 1u);
  EXPECT_EQ(config.mcp_servers[0].command, "mock");
  EXPECT_EQ(config.relay.base_url, "https://relay.example");
}

TEST(ConfigJsonTest, EmitsModernConfigKeys) {
  pp::dude::config::AppConfig config;
  config.promoted_mcp.url = "https://promoted.example/mcp";
  config.promoted_mcp.user_set = true;

  const pp::dude::config::Object out = pp::dude::config::AppConfigToObject(config);
  EXPECT_FALSE(out.contains("promoted_mcp")) << "the user's is the profile's (services.json, profile-model PM011)";
  EXPECT_FALSE(out.contains("mcp"));
}

TEST(ConfigJsonTest, ResolvesPromotedMcpFallbacks) {
  pp::dude::config::AppConfig defaults;
  defaults.promoted_mcp.url = "https://backend.example.test/mcp";

  EXPECT_EQ(pp::dude::config::ResolvePromotedMcp(defaults, defaults).url, "https://backend.example.test/mcp");

  pp::dude::config::AppConfig empty_promoted;
  EXPECT_EQ(pp::dude::config::ResolvePromotedMcp(empty_promoted, defaults).url, "https://backend.example.test/mcp");
}

TEST(ConfigJsonTest, RoundTripsMeshRoleFields) {
  pp::dude::config::AppConfig config;
  config.mesh.node_enabled = false;
  config.mesh.bootstrap_peers = {
      "/ip4/3.208.41.58/udp/443/adp/2/p2p/12D3KooWCmqCKgBL47m25WzUgiAPayf3GqKiRosmPvAqp2MQUFYR"};
  config.mesh.prefer_contacts_for_routing = false;
  config.mesh.direct_connections = pp::mesh::DirectAudience::Friendly;
  config.mesh.trusted_relays_only = true;
  config.mesh.reachable_without_relay = true;
  config.mesh.mesh_enabled = false;
  config.mesh.amp_udp_port = 18518;
  config.mesh.capabilities.circuit_relay = true;
  config.mesh.capabilities.media_relay = false;
  config.mesh.capabilities.dht = true;
  config.mesh.capabilities.ledger_gateway = true;
  config.mesh.dht.record_ttl_seconds = 7200;
  config.mesh.dht.find_peer_timeout_ms = 8000;
  config.mesh.pricing.media_relay.mode = "volunteer";
  config.mesh.media_relay_budget.default_per_user_up_bps = 12345;
  config.mesh.media_relay_video.serve_levels = {2};
  config.mesh.media_relay_video.carry_levels = 1;
  config.mesh.media_relay_video.strict = true;
  config.mesh.limits.max_links = 20000;
  config.mesh.capacity.group_calls = 64;

  const pp::dude::config::Object out = pp::dude::config::AppConfigToObject(config);
  ASSERT_TRUE(out.contains("mesh"));
  const pp::dude::config::Object* mesh = out.getObject("mesh");
  ASSERT_NE(mesh, nullptr);
  EXPECT_EQ(mesh->getIf<bool>("node_enabled"), false);
  EXPECT_FALSE(mesh->contains("listen_multiaddr"));
  EXPECT_FALSE(mesh->contains("enable_amp_stack"));
  EXPECT_FALSE(mesh->contains("max_connections"));
  ASSERT_NE(mesh->getArray("bootstrap_peers"), nullptr);
  EXPECT_EQ(mesh->getArray("bootstrap_peers")->elements.size(), 1u);
  EXPECT_EQ(mesh->getIf<bool>("prefer_contacts_for_routing"), false);
  EXPECT_EQ(mesh->getString("direct_connections"), "friendly");
  EXPECT_EQ(mesh->getIf<bool>("mesh_enabled"), false);
  EXPECT_EQ(mesh->getNonNegInt("amp_udp_port"), 18518);
  const pp::dude::config::Object* caps = mesh->getObject("capabilities");
  ASSERT_NE(caps, nullptr);
  EXPECT_EQ(caps->getIf<bool>("circuit_relay"), true);
  EXPECT_EQ(caps->getIf<bool>("media_relay"), false);
  EXPECT_EQ(caps->getIf<bool>("dht"), true);
  EXPECT_EQ(caps->getIf<bool>("ledger_gateway"), true);
  const pp::dude::config::Object* dht = mesh->getObject("dht");
  ASSERT_NE(dht, nullptr);
  EXPECT_EQ(dht->getNonNegInt("record_ttl_seconds"), 7200);
  // The link table is a limit (pp-cpp-core v4, mesh.limits); the old mesh.capacity.links is never written.
  const pp::dude::config::Object* limits = mesh->getObject("limits");
  ASSERT_NE(limits, nullptr);
  EXPECT_EQ(limits->getNonNegInt("max_links"), 20000);
  const pp::dude::config::Object* capacity = mesh->getObject("capacity");
  ASSERT_NE(capacity, nullptr);
  EXPECT_FALSE(capacity->contains("links"));

  pp::dude::config::AppConfig parsed;
  pp::dude::config::AppConfigFromObject(out, parsed);
  EXPECT_FALSE(parsed.mesh.node_enabled);
  ASSERT_EQ(parsed.mesh.bootstrap_peers.size(), 1u);
  EXPECT_EQ(parsed.mesh.bootstrap_peers[0], config.mesh.bootstrap_peers[0]);
  EXPECT_FALSE(parsed.mesh.prefer_contacts_for_routing);
  EXPECT_EQ(parsed.mesh.direct_connections, pp::mesh::DirectAudience::Friendly);
  EXPECT_TRUE(parsed.mesh.trusted_relays_only);
  EXPECT_TRUE(parsed.mesh.reachable_without_relay);
  EXPECT_FALSE(parsed.mesh.mesh_enabled);
  EXPECT_EQ(parsed.mesh.amp_udp_port, 18518);
  EXPECT_TRUE(parsed.mesh.capabilities.circuit_relay);
  EXPECT_FALSE(parsed.mesh.capabilities.media_relay);
  EXPECT_TRUE(parsed.mesh.capabilities.dht);
  EXPECT_TRUE(parsed.mesh.capabilities.ledger_gateway);
  EXPECT_EQ(parsed.mesh.dht.record_ttl_seconds, 7200);
  EXPECT_EQ(parsed.mesh.dht.find_peer_timeout_ms, 8000);
  EXPECT_EQ(parsed.mesh.media_relay_budget.default_per_user_up_bps, 12345);
  EXPECT_EQ(parsed.mesh.media_relay_video.serve_levels, std::vector<int>{2});
  EXPECT_EQ(parsed.mesh.media_relay_video.carry_levels, 1);
  EXPECT_TRUE(parsed.mesh.media_relay_video.strict);
  EXPECT_EQ(parsed.mesh.limits.max_links, std::optional<size_t>(20000u));
  EXPECT_EQ(parsed.mesh.capacity.group_calls, 64u);
  EXPECT_EQ(parsed.mesh.capacity.reservations, 0u) << "unset keeps the default";
}

TEST(ConfigJsonTest, RoundTripsDirectoryProviders) {
  pp::dude::config::AppConfig config;
  config.directory.base_url = "https://primary.example/api/relay";
  config.directory.transport = "http";
  config.directory.providers = {{"https://a.example/api/relay", "http"}, {"https://b.example/api/relay", "http"}};

  const pp::dude::config::Object out = pp::dude::config::AppConfigToObject(config);
  const pp::dude::config::Object* directory = out.getObject("directory");
  ASSERT_NE(directory, nullptr);
  ASSERT_NE(directory->getArray("providers"), nullptr);
  EXPECT_EQ(directory->getArray("providers")->elements.size(), 2u);

  pp::dude::config::AppConfig parsed;
  pp::dude::config::AppConfigFromObject(out, parsed);
  ASSERT_EQ(parsed.directory.providers.size(), 2u);
  EXPECT_EQ(parsed.directory.providers[0].base_url, "https://a.example/api/relay");
  EXPECT_EQ(parsed.directory.base_url, "https://primary.example/api/relay");

  pp::dude::config::DirectoryConfig providers_only;
  providers_only.providers = {{"https://only.example", "http"}};
  pp::core::NormalizeDirectoryConfig(providers_only);
  EXPECT_EQ(providers_only.base_url, "https://only.example");
  ASSERT_EQ(pp::core::EffectiveDirectoryProviders(providers_only).size(), 1u);
}

TEST(ConfigJsonTest, ProfilePrefsSidebarFieldsDefaultWhenAbsentAndRoundTrip) {
  // Preferences written before the sidebar fields existed must still load with defaults.
  auto legacy = pp::dude::config::TryParseObject(R"({ "schema_version": 14, "appearance": "dark" })");
  ASSERT_TRUE(legacy.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.sidebar_width_dp = 999;
  loaded.sidebar_collapsed = true;
  loaded.auxiliary_width_dp = 999;
  pp::dude::config::ProfilePrefsFromObject(*legacy, loaded);
  EXPECT_EQ(loaded.appearance, "dark");
  EXPECT_EQ(loaded.sidebar_width_dp, 320);
  EXPECT_FALSE(loaded.sidebar_collapsed);
  EXPECT_EQ(loaded.auxiliary_width_dp, 320);
  EXPECT_FALSE(loaded.show_advanced_settings) << "technical options stay hidden unless the user opted in";

  pp::dude::config::ProfilePreferences edited;
  edited.show_advanced_settings = true;
  edited.sidebar_width_dp = 360;
  edited.sidebar_collapsed = true;
  edited.auxiliary_width_dp = 400;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.sidebar_width_dp, 360);
  EXPECT_TRUE(parsed.sidebar_collapsed);
  EXPECT_EQ(parsed.auxiliary_width_dp, 400);
  EXPECT_TRUE(parsed.show_advanced_settings);
}

TEST(ConfigJsonTest, ProfilePrefsLanDiscoveryIsOffWhenAbsentAndAStoredOnStaysOn) {
  // Preferences from before the switch existed read "off": an upgrade never turns the OS local-network prompt on.
  auto legacy = pp::dude::config::TryParseObject(R"({ "schema_version": 16, "appearance": "dark" })");
  ASSERT_TRUE(legacy.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.lan_discovery_enabled = true; // whatever was in memory is replaced by what the file says
  pp::dude::config::ProfilePrefsFromObject(*legacy, loaded);
  EXPECT_FALSE(loaded.lan_discovery_enabled);

  auto stored_on = pp::dude::config::TryParseObject(R"({ "schema_version": 16, "lan_discovery_enabled": true })");
  ASSERT_TRUE(stored_on.has_value());
  pp::dude::config::ProfilePreferences on;
  pp::dude::config::ProfilePrefsFromObject(*stored_on, on);
  EXPECT_TRUE(on.lan_discovery_enabled) << "an explicit stored on is left alone";

  pp::dude::config::ProfilePreferences edited;
  edited.lan_discovery_enabled = true;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_TRUE(parsed.lan_discovery_enabled);
}

TEST(ConfigJsonTest, ProfilePrefsInvitePoliciesDefaultToEveryone) {
  pp::dude::config::ProfilePreferences fresh;
  EXPECT_EQ(fresh.call_invite_policy, "everyone");
  EXPECT_EQ(fresh.group_invite_policy, "everyone");
  EXPECT_EQ(pp::dude::config::UserPreferences::DefaultProfile().call_invite_policy, "everyone");
  EXPECT_EQ(pp::dude::config::UserPreferences::DefaultProfile().group_invite_policy, "everyone");

  auto parse = [](const char* json) {
    auto object = pp::dude::config::TryParseObject(json);
    EXPECT_TRUE(object.has_value());
    pp::dude::config::ProfilePreferences prefs;
    pp::dude::config::ProfilePrefsFromObject(*object, prefs);
    return prefs;
  };
  // The stored value stands (release 1 keeps no one-time reset from before it, RC017); a missing key reads as
  // everyone.
  const auto kept =
      parse(R"({ "schema_version": 16, "call_invite_policy": "contacts_only", "group_invite_policy": "nobody" })");
  EXPECT_EQ(kept.call_invite_policy, "contacts_only");
  EXPECT_EQ(kept.group_invite_policy, "nobody");
  const auto nobody = parse(R"({ "schema_version": 16, "call_invite_policy": "nobody" })");
  EXPECT_EQ(nobody.call_invite_policy, "nobody");
  EXPECT_EQ(nobody.group_invite_policy, "everyone");
  EXPECT_EQ(parse(R"({ "schema_version": 16 })").call_invite_policy, "everyone");
  EXPECT_EQ(parse(R"({ "schema_version": 16 })").group_invite_policy, "everyone");

  // A saved file survives a round trip unchanged.
  pp::dude::config::ProfilePreferences edited;
  edited.call_invite_policy = "contacts_only";
  pp::dude::config::ProfilePreferences round;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), round);
  EXPECT_EQ(round.call_invite_policy, "contacts_only");
}

TEST(ConfigJsonTest, ProfilePrefsHomeWidgetsHiddenDefaultsEmptyAndRoundTrips) {
  // Edit Home (DESIGN-pp-ui 8.16): the widgets switched off, device-only; absent = every widget shown.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.home_widgets_hidden = {"stale"};
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_TRUE(loaded.home_widgets_hidden.empty());

  pp::dude::config::ProfilePreferences edited;
  edited.home_widgets_hidden = {"brief", "new_people"};
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.home_widgets_hidden, (std::vector<std::string>{"brief", "new_people"}));

  // Edit Home's order: absent reads back as none (the default order), a written one comes back as it was.
  EXPECT_TRUE(loaded.home_widgets_order.empty());
  edited.home_widgets_order = {"brief", "favorites", "calls"};
  pp::dude::config::ProfilePreferences ordered;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), ordered);
  EXPECT_EQ(ordered.home_widgets_order, (std::vector<std::string>{"brief", "favorites", "calls"}));
}

TEST(ConfigJsonTest, ProfilePrefsStarredContactsRoundTripInStarOrder) {
  // Starred contacts (常用联系人) are kept in the order they were starred; absent reads back as none, a repeat once.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.starred_contacts = {"stale"};
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_TRUE(loaded.starred_contacts.empty());

  pp::dude::config::ProfilePreferences edited;
  edited.starred_contacts = {"c-2", "c-1"};
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.starred_contacts, (std::vector<std::string>{"c-2", "c-1"}));

  auto repeated = pp::dude::config::TryParseObject(R"({ "starred_contacts": ["a", "", "b", "a", 3] })");
  ASSERT_TRUE(repeated.has_value());
  pp::dude::config::ProfilePreferences cleaned;
  pp::dude::config::ProfilePrefsFromObject(*repeated, cleaned);
  EXPECT_EQ(cleaned.starred_contacts, (std::vector<std::string>{"a", "b"}));
}

TEST(ConfigJsonTest, ProfilePrefsRecoveryPhraseSeenRoundTripsAndDefaultsOff) {
  // Home's Security widget: absent (a fresh profile) reads as not yet seen; once set it stays set.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.recovery_phrase_seen = true;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_FALSE(loaded.recovery_phrase_seen);

  pp::dude::config::ProfilePreferences edited;
  edited.recovery_phrase_seen = true;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_TRUE(parsed.recovery_phrase_seen);
}

TEST(ConfigJsonTest, ScreenProtectionDefaultsOnForExistingProfilesAndRoundTripsOff) {
  auto legacy = pp::dude::config::TryParseObject(R"({ "schema_version": 16 })");
  ASSERT_TRUE(legacy.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.screen_protection = false;
  pp::dude::config::ProfilePrefsFromObject(*legacy, loaded);
  EXPECT_TRUE(loaded.screen_protection);

  pp::dude::config::ProfilePreferences edited;
  edited.screen_protection = false;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_FALSE(parsed.screen_protection);
}

TEST(ConfigJsonTest, ProfilePrefsUnlockGraceMinutesRoundTripsAndRejectsOddValues) {
  // PIN grace window (#21): absent reads 15; 0/5/15/60/-1 (always) round-trip; anything else reads back as 15.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.unlock_grace_minutes = 60;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_EQ(loaded.unlock_grace_minutes, 15);

  for (int minutes : {0, 5, 15, 60, pp::core::kUnlockGraceAlways}) {
    pp::dude::config::ProfilePreferences edited;
    edited.unlock_grace_minutes = minutes;
    pp::dude::config::ProfilePreferences parsed;
    pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
    EXPECT_EQ(parsed.unlock_grace_minutes, minutes);
  }

  for (const char* odd_json :
       {R"({ "unlock_grace_minutes": 7 })", R"({ "unlock_grace_minutes": -2 })", R"({ "unlock_grace_minutes": -60 })",
        R"({ "unlock_grace_minutes": 100000 })", R"({ "unlock_grace_minutes": "15" })"}) {
    auto odd = pp::dude::config::TryParseObject(odd_json);
    ASSERT_TRUE(odd.has_value());
    pp::dude::config::ProfilePreferences parsed;
    parsed.unlock_grace_minutes = 0;
    pp::dude::config::ProfilePrefsFromObject(*odd, parsed);
    EXPECT_EQ(parsed.unlock_grace_minutes, 15) << odd_json;
  }
}

TEST(ConfigJsonTest, ProfilePrefsPinDigitsUnknownWhenAbsentAndRejectsOddValues) {
  // DEV/PLAN-pin-gate-redesign.md B: absent = unknown (no schema bump); 0 (a text PIN) and 4..8 round-trip; anything
  // else reads back as unknown.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.pin_digits = 6;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_EQ(loaded.pin_digits, std::nullopt);
  EXPECT_FALSE(pp::dude::config::ProfilePrefsToObject(loaded).getIf<int64_t>("pin_digits").has_value())
      << "unknown is not written";

  for (int digits : {0, 6}) {
    pp::dude::config::ProfilePreferences edited;
    edited.pin_digits = digits;
    pp::dude::config::ProfilePreferences parsed;
    pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
    EXPECT_EQ(parsed.pin_digits, digits);
  }

  for (const char* odd_json :
       {R"({ "pin_digits": 3 })", R"({ "pin_digits": 9 })", R"({ "pin_digits": -1 })", R"({ "pin_digits": true })"}) {
    auto odd = pp::dude::config::TryParseObject(odd_json);
    ASSERT_TRUE(odd.has_value());
    pp::dude::config::ProfilePreferences parsed;
    parsed.pin_digits = 6;
    pp::dude::config::ProfilePrefsFromObject(*odd, parsed);
    EXPECT_EQ(parsed.pin_digits, std::nullopt) << odd_json;
  }
}

TEST(ConfigJsonTest, ProfilePrefsComposerVoiceModeLastRoundTripsAndDefaultsOff) {
  // Additive optional device-local boolean (no schema bump): absent reads false (keyboard); once set it stays set.
  pp::dude::config::ProfilePreferences fresh;
  EXPECT_FALSE(fresh.composer_voice_mode_last);

  pp::dude::config::ProfilePreferences edited;
  edited.composer_voice_mode_last = true;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_TRUE(parsed.composer_voice_mode_last);

  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 16 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.composer_voice_mode_last = true;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_FALSE(loaded.composer_voice_mode_last);
}

TEST(ConfigJsonTest, ProfilePrefsAccountSyncPendingRoundTripsAndAbsentMeansNotPending) {
  pp::dude::config::ProfilePreferences fresh;
  EXPECT_FALSE(fresh.account_sync_pending);

  pp::dude::config::ProfilePreferences edited;
  edited.account_sync_pending = true;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_TRUE(parsed.account_sync_pending);

  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 16 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.account_sync_pending = true;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_FALSE(loaded.account_sync_pending);
}

TEST(ConfigJsonTest, ProfilePrefsOldFileWithoutComposerVoiceModeReadsUnchanged) {
  auto old_file =
      pp::dude::config::TryParseObject(R"({ "schema_version": 16, "theme": "themes/base.rcss", "language": "en",
                                           "pin_digits": 6, "show_notifications": false })");
  ASSERT_TRUE(old_file.has_value());
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(*old_file, parsed);
  EXPECT_FALSE(parsed.composer_voice_mode_last);
  EXPECT_EQ(parsed.schema_version, 16);
  EXPECT_EQ(parsed.language, "en");
  EXPECT_EQ(parsed.pin_digits, 6);
  EXPECT_FALSE(parsed.show_notifications);
}

TEST(ConfigJsonTest, ProfilePrefsHomeShowDynamicRoundTripsAndDefaultsOff) {
  // Minimal AI-first Home: absent (a fresh or pre-existing profile) reads off; once set it stays set.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.home_show_dynamic = true;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_FALSE(loaded.home_show_dynamic);

  pp::dude::config::ProfilePreferences edited;
  edited.home_show_dynamic = true;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_TRUE(parsed.home_show_dynamic);
}

TEST(ConfigJsonTest, ProfilePrefsHomeAnimatedLogoRoundTripsAndDefaultsOn) {
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.home_animated_logo = false;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_TRUE(loaded.home_animated_logo);

  pp::dude::config::ProfilePreferences edited;
  edited.home_animated_logo = false;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_FALSE(parsed.home_animated_logo);
}

TEST(ConfigJsonTest, ProfilePrefsAiDotDefaultsRoundTripAndUnknownLook) {
  // Phone AI dot (DESIGN-pp-ui §8.14): on, two eyes, medium, right edge, 600 down its band unless written otherwise.
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 14 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::ProfilePreferences loaded;
  pp::dude::config::ProfilePrefsFromObject(*absent, loaded);
  EXPECT_TRUE(loaded.ai_dot_shown);
  EXPECT_EQ(loaded.ai_dot_look, "auto") << "a different look each day unless one is picked";
  EXPECT_EQ(loaded.ai_dot_size, "m");
  EXPECT_FALSE(loaded.ai_dot_left);
  EXPECT_EQ(loaded.ai_dot_y_permille, 600);

  pp::dude::config::ProfilePreferences edited;
  edited.ai_dot_shown = false;
  edited.ai_dot_look = "c";
  edited.ai_dot_size = "l";
  edited.ai_dot_left = true;
  edited.ai_dot_y_permille = 125;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_FALSE(parsed.ai_dot_shown);
  EXPECT_EQ(parsed.ai_dot_look, "c");
  EXPECT_EQ(parsed.ai_dot_size, "l");
  EXPECT_TRUE(parsed.ai_dot_left);
  EXPECT_EQ(parsed.ai_dot_y_permille, 125);

  pp::dude::config::ProfilePreferences automatic;
  automatic.ai_dot_look = "auto";
  pp::dude::config::ProfilePreferences automatic_parsed;
  automatic_parsed.ai_dot_look = "d";
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(automatic), automatic_parsed);
  EXPECT_EQ(automatic_parsed.ai_dot_look, "auto") << "auto survives a round trip";

  auto odd =
      pp::dude::config::TryParseObject(R"({ "ai_dot_look": "Z!", "ai_dot_size": "xl", "ai_dot_y_permille": 5000 })");
  ASSERT_TRUE(odd.has_value());
  pp::dude::config::ProfilePreferences clamped;
  pp::dude::config::ProfilePrefsFromObject(*odd, clamped);
  EXPECT_EQ(clamped.ai_dot_look, "auto") << "not a look id";

  // A downloaded look's id (contracts/MASCOT_PACKS.md § The look pref) is kept, known or not.
  auto pack_look = pp::dude::config::TryParseObject(R"({ "ai_dot_look": "xmas-2026" })");
  ASSERT_TRUE(pack_look.has_value());
  pp::dude::config::ProfilePreferences kept;
  pp::dude::config::ProfilePrefsFromObject(*pack_look, kept);
  EXPECT_EQ(kept.ai_dot_look, "xmas-2026");
  EXPECT_EQ(clamped.ai_dot_size, "m");
  EXPECT_EQ(clamped.ai_dot_y_permille, 1000);
}

TEST(ConfigJsonTest, AttachmentAutoNetworkFlagsDefaultRoundTripAndNormalize) {
  auto legacy =
      pp::dude::config::TryParseObject(R"({ "schema_version": 14, "attachment_download_policy": "always_auto" })");
  ASSERT_TRUE(legacy.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.attachment_auto_on_wifi = false;
  loaded.attachment_auto_on_cellular = true;
  pp::dude::config::ProfilePrefsFromObject(*legacy, loaded);
  EXPECT_EQ(loaded.attachment_download_policy, "always_auto");
  EXPECT_TRUE(loaded.attachment_auto_on_wifi);
  EXPECT_FALSE(loaded.attachment_auto_on_cellular);

  pp::dude::config::ProfilePreferences edited;
  edited.attachment_download_policy = "always_auto";
  edited.attachment_auto_on_wifi = false;
  edited.attachment_auto_on_cellular = true;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.attachment_download_policy, "always_auto");
  EXPECT_FALSE(parsed.attachment_auto_on_wifi);
  EXPECT_TRUE(parsed.attachment_auto_on_cellular);

  edited.attachment_auto_on_cellular = false;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.attachment_download_policy, "smart") << "all automatic with no network ticked is the default";
}

TEST(ConfigJsonTest, NotificationPreviewDefaultsToShownWhenAbsentAndRoundTrips) {
  auto legacy = pp::dude::config::TryParseObject(R"({ "schema_version": 14, "show_notifications": true })");
  ASSERT_TRUE(legacy.has_value());
  pp::dude::config::ProfilePreferences loaded;
  loaded.show_notification_preview = false;
  pp::dude::config::ProfilePrefsFromObject(*legacy, loaded);
  EXPECT_TRUE(loaded.show_notification_preview);

  pp::dude::config::ProfilePreferences hidden;
  hidden.show_notification_preview = false;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(hidden), parsed);
  EXPECT_FALSE(parsed.show_notification_preview);
}

namespace {

// Answers every lookup, so the test sees which names the config layer is willing to ask for.
class RecordingCredentialStore final : public pp::dude::config::ICredentialStore {
public:
  std::string Get(const std::string& key) const override {
    asked.push_back(key);
    return "value-of-" + key;
  }
  mutable std::vector<std::string> asked;
};

} // namespace

// PB-035: `api_key_env` names an API-key variable, nothing else. A config file must not be able to read an
// arbitrary environment variable (a cloud secret, a session token) and send it as the bearer key.
TEST(ConfigJsonTest, ApiKeyEnvOnlyReadsApiKeyVariables) {
  RecordingCredentialStore store;
  pp::dude::config::ICredentialStore::SetInstance(&store);

  EXPECT_TRUE(pp::dude::config::IsApiKeyEnvName("OPENAI_API_KEY"));
  EXPECT_TRUE(pp::dude::config::IsApiKeyEnvName("BRAVE_SEARCH_API_KEY"));
  EXPECT_FALSE(pp::dude::config::IsApiKeyEnvName("AWS_SECRET_ACCESS_KEY"));
  EXPECT_FALSE(pp::dude::config::IsApiKeyEnvName("HOME"));
  EXPECT_FALSE(pp::dude::config::IsApiKeyEnvName("_API_KEY"));
  EXPECT_FALSE(pp::dude::config::IsApiKeyEnvName("openai_api_key"));
  EXPECT_FALSE(pp::dude::config::IsApiKeyEnvName("X_API_KEY "));

  auto bad = pp::dude::config::TryParseObject(R"({
    "llm": { "api_key_env": "AWS_SECRET_ACCESS_KEY" }
  })");
  ASSERT_TRUE(bad.has_value());
  pp::dude::config::AppConfig config;
  pp::dude::config::AppConfigFromObject(*bad, config);
  pp::dude::config::ResolveConfigCredentials(config);
  EXPECT_TRUE(config.llm.api_key.empty());
  EXPECT_TRUE(store.asked.empty()) << "a rejected name must not even be looked up";

  auto good = pp::dude::config::TryParseObject(R"({
    "llm": { "api_key_env": "OPENAI_API_KEY" }
  })");
  ASSERT_TRUE(good.has_value());
  pp::dude::config::AppConfig ok;
  pp::dude::config::AppConfigFromObject(*good, ok);
  pp::dude::config::ResolveConfigCredentials(ok);
  EXPECT_EQ(ok.llm.api_key, "value-of-OPENAI_API_KEY");

  pp::dude::config::ICredentialStore::SetInstance(nullptr);
}

// PB-037: a key that came from an environment variable is never written back to config.json. Saving keeps
// the `api_key_env` reference and omits the resolved value.
TEST(ConfigJsonTest, SavingKeepsEnvReferencesAndNeverWritesResolvedKeys) {
  RecordingCredentialStore store;
  pp::dude::config::ICredentialStore::SetInstance(&store);

  auto parsed = pp::dude::config::TryParseObject(R"({
    "llm": { "api_key_env": "OPENAI_API_KEY" }
  })");
  ASSERT_TRUE(parsed.has_value());
  pp::dude::config::AppConfig config;
  pp::dude::config::AppConfigFromObject(*parsed, config);
  pp::dude::config::ResolveConfigCredentials(config);
  ASSERT_EQ(config.llm.api_key, "value-of-OPENAI_API_KEY");

  const std::string saved = pp::dude::config::DumpJson(pp::dude::config::ConfigToObject(config, 1));
  EXPECT_EQ(saved.find("value-of-"), std::string::npos) << saved;
  EXPECT_NE(saved.find("OPENAI_API_KEY"), std::string::npos) << saved;

  // A key the user typed never reaches config.json either: it belongs to the profile's secrets.enc.
  pp::dude::config::AppConfig typed;
  typed.llm.api_key = "sk-typed";
  typed.llm_api_key_env.clear();
  const std::string typed_saved = pp::dude::config::DumpJson(pp::dude::config::ConfigToObject(typed, 1));
  EXPECT_EQ(typed_saved.find("sk-typed"), std::string::npos) << typed_saved;
  EXPECT_EQ(typed_saved.find("\"api_key\""), std::string::npos) << typed_saved;

  pp::dude::config::ICredentialStore::SetInstance(nullptr);
}

TEST(ConfigJsonTest, ProfilePrefsRecoveryReminderRoundTripsAndClamps) {
  pp::dude::config::ProfilePreferences edited;
  edited.recovery_reminder_dismissals = 1;
  edited.recovery_reminder_dismissed_ms = 1700000000000;
  pp::dude::config::ProfilePreferences parsed;
  pp::dude::config::ProfilePrefsFromObject(pp::dude::config::ProfilePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.recovery_reminder_dismissals, 1);
  EXPECT_EQ(parsed.recovery_reminder_dismissed_ms, 1700000000000);

  auto odd = pp::dude::config::TryParseObject(
      R"({ "recovery_reminder_dismissals": 9, "recovery_reminder_dismissed_ms": -5 })");
  ASSERT_TRUE(odd.has_value());
  pp::dude::config::ProfilePrefsFromObject(*odd, parsed);
  EXPECT_EQ(parsed.recovery_reminder_dismissals, 2);
  EXPECT_EQ(parsed.recovery_reminder_dismissed_ms, 0);
}

TEST(ConfigJsonTest, MachinePrefsUpdateCardFieldsAreOptionalAndRoundTrip) {
  pp::dude::config::MachinePreferences fresh;
  auto absent = pp::dude::config::TryParseObject(
      R"({ "schema_version": 1, "active_profile_id": "qa", "show_tester_options": true })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::MachinePrefsFromObject(*absent, fresh);
  EXPECT_EQ(fresh.update_card_version, "");
  EXPECT_EQ(fresh.update_card_dismissals, 0);
  EXPECT_EQ(fresh.update_card_dismissed_ms, 0);
  EXPECT_TRUE(fresh.show_tester_options);

  pp::dude::config::MachinePreferences edited;
  edited.update_card_version = "1.2.0";
  edited.update_card_dismissals = 1;
  edited.update_card_dismissed_ms = 1700000000000;
  pp::dude::config::MachinePreferences parsed;
  pp::dude::config::MachinePrefsFromObject(pp::dude::config::MachinePrefsToObject(edited), parsed);
  EXPECT_EQ(parsed.update_card_version, "1.2.0");
  EXPECT_EQ(parsed.update_card_dismissals, 1);
  EXPECT_EQ(parsed.update_card_dismissed_ms, 1700000000000);
}

TEST(ConfigJsonTest, MachinePrefsCloseActionIsOptionalAndRoundTrips) {
  pp::dude::config::MachinePreferences fresh;
  auto absent = pp::dude::config::TryParseObject(R"({ "schema_version": 1 })");
  ASSERT_TRUE(absent.has_value());
  pp::dude::config::MachinePrefsFromObject(*absent, fresh);
  EXPECT_EQ(fresh.close_action, "ask");
  EXPECT_FALSE(pp::dude::config::MachinePrefsToObject(fresh).contains("close_action")) << "the default is not written";

  for (const char* choice : {"background", "quit"}) {
    pp::dude::config::MachinePreferences edited;
    edited.close_action = choice;
    pp::dude::config::MachinePreferences parsed;
    pp::dude::config::MachinePrefsFromObject(pp::dude::config::MachinePrefsToObject(edited), parsed);
    EXPECT_EQ(parsed.close_action, choice);
  }
}

TEST(ConfigJsonTest, MachinePrefsUnknownCloseActionFallsBackToAsk) {
  auto object = pp::dude::config::TryParseObject(R"({ "schema_version": 1, "close_action": "minimize" })");
  ASSERT_TRUE(object.has_value());
  pp::dude::config::MachinePreferences parsed;
  pp::dude::config::MachinePrefsFromObject(*object, parsed);
  EXPECT_EQ(parsed.close_action, "ask");
}

// pp-node node-relay NR001: `node.<service>` is kept as the file has it — a build reads the services it has, and a
// writer never drops the others'.
TEST(ConfigJsonTest, KeepsTheNodeServicesSectionAsWritten) {
  auto file = pp::dude::config::TryParseObject(R"({ "node": { "relay": { "enabled": true, "retention_days": 3 },
                                                  "files": { "max_bytes": 1024 } } })");
  ASSERT_TRUE(file.has_value());
  pp::dude::config::AppConfig config;
  pp::dude::config::AppConfigFromObject(*file, config);
  const pp::dude::config::Object* relay = config.node.getObject("relay");
  ASSERT_NE(relay, nullptr);
  EXPECT_EQ(relay->getIf<bool>("enabled"), true);
  EXPECT_EQ(relay->getIf<int64_t>("retention_days"), 3);
  ASSERT_NE(config.node.getObject("files"), nullptr) << "a service this build does not know is kept too";

  const pp::dude::config::Object out = pp::dude::config::AppConfigToObject(config);
  ASSERT_NE(out.getObject("node"), nullptr);
  EXPECT_EQ(out.getObject("node")->getObject("relay")->getIf<int64_t>("retention_days"), 3);
  EXPECT_FALSE(pp::dude::config::AppConfigToObject(pp::dude::config::AppConfig{}).contains("node"))
      << "nothing written when there is none";
}

// Developer builds read `dev_mascot_date` (MascotFigure.h MascotDateOverride decides whether it counts); a file keeps it
// through saves, and a config without it writes nothing.
TEST(ConfigJsonTest, KeepsTheDevMascotDateOnlyWhenSet) {
  auto file = pp::dude::config::TryParseObject(R"({ "dev_mascot_date": "2026-12-21" })");
  ASSERT_TRUE(file.has_value());
  pp::dude::config::AppConfig config;
  pp::dude::config::AppConfigFromObject(*file, config);
  EXPECT_EQ(config.dev_mascot_date, "2026-12-21");
  EXPECT_EQ(pp::dude::config::AppConfigToObject(config).getString("dev_mascot_date"), "2026-12-21");
  EXPECT_FALSE(pp::dude::config::AppConfigToObject(pp::dude::config::AppConfig{}).contains("dev_mascot_date"));
}
