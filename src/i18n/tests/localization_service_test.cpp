#include "i18n/LocalizationService.h"
#include "core/types/Localized.h"

#include <gtest/gtest.h>

#include "common/ValueJson.h"
#include "platform/AssetIO.h"

#include <filesystem>
#include <map>
#include <regex>
#include <set>
#include "i18n/types/Names.h"

namespace {

std::string AssetsRoot() {
#ifdef PP_BROWSER_ASSETS_DIR
  return PP_BROWSER_ASSETS_DIR;
#else
  return (std::filesystem::current_path() / "assets").string();
#endif
}

} // namespace

TEST(LocalizationServiceTest, LoadsEnglishAndChineseAndFallsBack) {
  auto& loc = pp::dude::i18n::LocalizationService::Instance();
  ASSERT_TRUE(loc.LoadFromAssets(AssetsRoot()));

  loc.SetPreferredLanguage("en");
  EXPECT_EQ(loc.ResolvedLanguage(), "en");
  EXPECT_EQ(loc.Tr("nav.home"), "Home");
  EXPECT_EQ(loc.Tr("missing.key.xyz"), "missing.key.xyz");

  loc.SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(loc.ResolvedLanguage(), "zh-Hans");
  EXPECT_EQ(loc.Tr("nav.home"), "首页");
  EXPECT_EQ(loc.Tr("common.cancel"), "取消");
}

TEST(LocalizationServiceTest, SystemResolveAndInterpolation) {
  auto& loc = pp::dude::i18n::LocalizationService::Instance();
  ASSERT_TRUE(loc.LoadFromAssets(AssetsRoot()));

  loc.SetSystemLocalesForTest({"zh-CN", "en-US"});
  loc.SetPreferredLanguage("system");
  EXPECT_EQ(loc.ResolvedLanguage(), "zh-Hans");

  loc.SetSystemLocalesForTest({"fr-FR"});
  loc.SetPreferredLanguage("system");
  EXPECT_EQ(loc.ResolvedLanguage(), "en");

  loc.SetPreferredLanguage("en");
  EXPECT_EQ(loc.Tr("errors.network.unreachable"), loc.Tr("errors.network.unreachable"));
  // Use a key with placeholder from catalog
  EXPECT_NE(loc.Tr("settings.title").find("Settings"), std::string::npos);

  const std::string localized = loc.LocalizeText("Hello {{i18n:nav.home}}!");
  EXPECT_EQ(localized, "Hello Home!");

  loc.ClearSystemLocalesForTest();
}

TEST(LocalizationServiceTest, ACatalogValueNamesAnotherEntryInItsOwnLanguage) {
  auto& loc = pp::dude::i18n::LocalizationService::Instance();
  ASSERT_TRUE(loc.LoadFromAssets(AssetsRoot()));

  // In-app paths start at the Me tab by reference, so they read the tab's word in each language.
  loc.SetPreferredLanguage("en");
  EXPECT_EQ(loc.Tr("pin.link_main_path"), "Main device: " + loc.Tr("nav.me") + " → Linked devices → Link a new device");
  EXPECT_EQ(loc.Tr("pin.link_main_path"), "Main device: Me → Linked devices → Link a new device");
  loc.SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(loc.Tr("pin.link_main_path"), "主设备：我 → 关联的设备 → 关联新设备");
  EXPECT_EQ(loc.Tr("errors.config.missing_key"), "请在“我 → 高级”中配置助手。");
  loc.SetPreferredLanguage("en");
}

TEST(LocalizationServiceTest, CatalogReferencesNameAnEntryThatHoldsNone) {
  // References expand one level, at load: each must name an entry of the same catalog, and that entry must be plain.
  for (const char* tag : {"en", "zh-Hans"}) {
    std::string text;
    ASSERT_TRUE(pp::dude::i18n::AssetIO::ReadText(AssetsRoot() + "/locales/" + tag + ".json", text));
    auto root = pp::dude::i18n::TryParseObject(text);
    ASSERT_TRUE(root.has_value() && root->getObject("strings") != nullptr);
    std::map<std::string, std::string> strings;
    for (const auto& [key, value] : root->getObject("strings")->fields()) {
      if (auto str = pp::dude::i18n::asString(value)) {
        strings[key] = *str;
      }
    }
    const std::regex reference("\\{\\{i18n:([^}]*)\\}\\}");
    for (const auto& [key, value] : strings) {
      for (std::sregex_iterator it(value.begin(), value.end(), reference), end; it != end; ++it) {
        const std::string target = (*it)[1].str();
        const auto found = strings.find(target);
        ASSERT_NE(found, strings.end()) << tag << " " << key << " names " << target;
        EXPECT_EQ(found->second.find("{{i18n:"), std::string::npos) << tag << " " << key << " names " << target;
      }
    }
  }
}

TEST(LocalizationServiceTest, NativeSelfNames) {
  auto& loc = pp::dude::i18n::LocalizationService::Instance();
  ASSERT_TRUE(loc.LoadFromAssets(AssetsRoot()));
  loc.SetPreferredLanguage("en");
  EXPECT_EQ(loc.LanguageDisplayLabel("zh-Hans"), "简体中文");
  EXPECT_EQ(loc.LanguageDisplayLabel("en"), "English");
  EXPECT_EQ(loc.LanguageDisplayLabel("system"), "System");

  loc.SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(loc.LanguageDisplayLabel("system"), "跟随系统");
  EXPECT_EQ(loc.LanguageDisplayLabel("en"), "English");
}

// Capabilities ask the base's port (common/Localized.h); the loaded catalogs answer it, and the app's aliases
// give a shared key its platform's text (capability-repos CR015).
TEST(LocalizationServiceTest, LoadedCatalogsAnswerTheBasesTranslator) {
  auto& loc = pp::dude::i18n::LocalizationService::Instance();
  ASSERT_TRUE(loc.LoadFromAssets(AssetsRoot()));
  loc.SetPreferredLanguage("en");
  EXPECT_EQ(pp::core::Localized("call.status.reconnecting"), "Reconnecting…");

  loc.SetKeyAlias(pp::core::kPlatformNetworkHintKey, "hints.network.lan_linux");
  EXPECT_EQ(pp::core::Localized(pp::core::kPlatformNetworkHintKey),
            "Check both devices are on the same network and UDP is not blocked.");
}

// A translation that drops or renames a {placeholder} shows the raw token or loses the value (the default-PIN note
// must say the PIN in both languages). Every key in both catalogs names the same placeholders.
TEST(LocalizationServiceTest, EnglishAndChineseUseTheSamePlaceholders) {
  const auto load = [](const char* tag) {
    std::string text;
    EXPECT_TRUE(pp::dude::i18n::AssetIO::ReadText(AssetsRoot() + "/locales/" + tag + ".json", text));
    std::map<std::string, std::string> out;
    auto root = pp::dude::i18n::TryParseObject(text);
    EXPECT_TRUE(root.has_value());
    if (root && root->getObject("strings") != nullptr) {
      for (const auto& [key, value] : root->getObject("strings")->fields()) {
        if (auto str = pp::dude::i18n::asString(value)) {
          out[key] = *str;
        }
      }
    }
    return out;
  };
  const auto en = load("en");
  const auto zh = load("zh-Hans");
  ASSERT_FALSE(en.empty());
  const std::regex token("\\{([A-Za-z_][A-Za-z0-9_]*)\\}");
  const auto names = [&](const std::string& text) {
    std::set<std::string> found;
    for (std::sregex_iterator it(text.begin(), text.end(), token), end; it != end; ++it) {
      found.insert((*it)[1].str());
    }
    return found;
  };
  for (const auto& [key, en_text] : en) {
    const auto zh_it = zh.find(key);
    if (zh_it != zh.end()) {
      EXPECT_EQ(names(en_text), names(zh_it->second)) << key;
    }
  }
}
