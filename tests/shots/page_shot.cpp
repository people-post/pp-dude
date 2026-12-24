// pp_dude_page_shot: one page of the app drawn by the real renderer (the desktop GL backend), with the app's fonts,
// stylesheets and theme, on a phone-sized pushed page, so a change to how a page looks can be seen without a device.
// scripts/dev/page_shot.sh runs it on a virtual display and saves the window as a PNG; it is never run by ctest.
//
//   pp_dude_page_shot [--width-dp N] [--height-dp N] [--ratio N] [--theme light|dark] [--language en|zh-Hans]
//                     [--scroll-to SELECTOR] document|attachment FILE
//
// The window ("pp-page-shot") is drawn a few frames, then "ready" is printed and it stays drawn until stdin closes.
// Pages: `document` (DocumentPages, as the app opens its own file: Text, Markdown, HTML or PDF by its name), and
// `attachment` (the same file as a chat's attachment opens: read first, with "Open in another app" and what an
// attachment's page says). Another page is one more branch of Scene below.
#include "i18n/LocalizationService.h"
#include "platform/IAssetLocator.h"
#include "platform/ui/RmlUi_Backend.h"
#include "present/document/Document.h"
#include "present/document/DocumentPages.h"
#include "present/shell/DeferredStartup.h"
#include "view/ViewCatalog.h"
#include "view/shell/DataModelHost.h"

#include <SDL3/SDL.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace pp::dude;

constexpr const char* kTitle = "pp-page-shot";

class SourceAssets : public platform::IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).lexically_normal().string();
  }
};

std::string ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string Asset(const std::string& relative) {
  return ReadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative);
}

struct Options {
  int width_dp = 390;
  int height_dp = 844;
  float ratio = 2;
  std::string theme = "light";
  std::string language = "en";
  std::string scroll_to;
  std::vector<std::string> scene;
};

bool ParseOptions(const int argc, char** argv, Options& out) {
  for (int k = 1; k < argc; ++k) {
    const std::string arg = argv[k];
    const bool has_value = k + 1 < argc;
    if (arg == "--width-dp" && has_value) {
      out.width_dp = std::atoi(argv[++k]);
    } else if (arg == "--height-dp" && has_value) {
      out.height_dp = std::atoi(argv[++k]);
    } else if (arg == "--ratio" && has_value) {
      out.ratio = static_cast<float>(std::atof(argv[++k]));
    } else if (arg == "--theme" && has_value) {
      out.theme = argv[++k];
    } else if (arg == "--language" && has_value) {
      out.language = argv[++k];
    } else if (arg == "--scroll-to" && has_value) {
      out.scroll_to = argv[++k];
    } else {
      out.scene.push_back(arg);
    }
  }
  return out.width_dp > 0 && out.height_dp > 0 && out.ratio > 0 && (out.theme == "light" || out.theme == "dark") &&
         !out.scene.empty();
}

/** The app's fonts, as Application and DeferredStartup load them. */
void LoadAppFonts() {
  const std::string fonts = std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/";
  ui::LoadFontFace(fonts + "LatoLatin-Regular.ttf");
  for (const char* file : {"Inter-Regular.ttf", "Inter-Medium.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf"}) {
    ui::LoadFontFace(fonts + file);
  }
  present::LoadChineseFonts();
  // The emoji, as DeferredStartup adds them: fallback faces, the colour one first.
  for (const char* file : {"NotoColorEmoji.ttf", "NotoEmoji-Regular.ttf"}) {
    ui::LoadFontFace(fonts + file, /*fallback_face=*/true);
  }
}

/** A page's view on a phone's pushed page, with the app's stylesheets in `theme`. */
std::string PageRml(const std::string& view_key, const Options& options) {
  const std::string size =
      "width: " + std::to_string(options.width_dp) + "dp; height: " + std::to_string(options.height_dp) + "dp;";
  return "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
         Asset("themes/rail.rcss") + Asset("themes/colors-" + options.theme + ".rcss") +
         "</style></head><body class=\"shell-body\" style=\"padding: 0; font-family: LatoLatin; font-size: 15dp;\">"
         "<div class=\"shell-layer shell-layer-transient shell-layer-compact\" style=\"position: absolute; top: 0; "
         "left: 0; " +
         size + "\"><div class=\"shell-pane shell-pane-transient\" style=\"" + size + "\">" +
         view::ViewCatalog::LoadBody(view_key) + "</div></div></body></rml>";
}

/** What a page needs alive while it is drawn. */
struct Scene {
  std::unique_ptr<present::DocumentPages> document_pages;
};

/** Fills the page's model for `options.scene` and returns its view key; empty when the scene is unknown. */
std::string StartScene(ui::Context* context, const Options& options, Scene& scene) {
  const std::vector<std::string>& args = options.scene;
  if ((args[0] == "document" || args[0] == "attachment") && args.size() == 2) {
    scene.document_pages = std::make_unique<present::DocumentPages>();
    scene.document_pages->RegisterModel(context);
    view::ShellNavigationPorts shell;
    shell.push_page = [](const view::PaneSpec&) { return 1; };
    scene.document_pages->BindShellNavigation(shell);
    present::Document document;
    document.title = std::filesystem::path(args[1]).filename().string();
    document.format = present::DocumentFormatOfName(document.title);
    document.bytes = ReadFile(args[1]);
    if (args[0] == "attachment") {
      present::ReadDocument read = present::ReadDocumentOf(document.title, document.format, document.bytes);
      read.source = present::DocumentSource{"thread", "message"};
      scene.document_pages->OpenRead(read);
    } else {
      scene.document_pages->Open(document);
    }
    return present::DocumentPages::kKey;
  }
  return {};
}

} // namespace

int main(int argc, char** argv) {
  Options options;
  if (!ParseOptions(argc, argv, options)) {
    std::cerr << "usage: pp_dude_page_shot [--width-dp N] [--height-dp N] [--ratio N] [--theme light|dark] "
                 "[--language en|zh-Hans] [--scroll-to SELECTOR] document|attachment FILE\n";
    return 2;
  }
  SourceAssets assets;
  platform::IAssetLocator::SetInstance(&assets);
  // The app's words, in `--language`, as the views' {{i18n:...}} and the pages' texts are read.
  if (!i18n::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR)) {
    std::cerr << "no locales under " << PP_BROWSER_ASSETS_DIR << "\n";
    return 1;
  }
  i18n::LocalizationService::Instance().SetPreferredLanguage(options.language);
  const int width = static_cast<int>(static_cast<float>(options.width_dp) * options.ratio);
  const int height = static_cast<int>(static_cast<float>(options.height_dp) * options.ratio);
  if (!Backend::Initialize(kTitle, width, height, false)) {
    std::cerr << "no window (is DISPLAY set?)\n";
    return 1;
  }
  int windows = 0;
  if (SDL_Window** list = SDL_GetWindows(&windows); list != nullptr) {
    if (windows > 0) {
      SDL_ShowWindow(list[0]);
    }
    SDL_free(list);
  }
  ui::SetSystemInterface(Backend::GetSystemInterface());
  ui::SetRenderInterface(Backend::GetRenderInterface());
  if (!ui::Initialise()) {
    return 1;
  }
  LoadAppFonts();
  ui::Context* context = ui::CreateContext(kTitle, {width, height});
  context->SetDensityIndependentPixelRatio(options.ratio);
  context->ActivateTheme(options.theme, true);
  int status = 0;
  {
    Scene scene;
    const std::string view_key = StartScene(context, options, scene);
    ui::ElementDocument* document =
        view_key.empty() ? nullptr : context->LoadDocumentFromMemory(PageRml(view_key, options));
    if (document == nullptr) {
      std::cerr << "unknown page or no view: " << options.scene[0] << "\n";
      status = 2;
    } else {
      document->Show();
      const auto draw = [context]() {
        context->Update();
        Backend::BeginFrame();
        context->Render();
        Backend::PresentFrame();
      };
      for (int frame = 0; frame < 4; ++frame) {
        draw();
      }
      if (!options.scroll_to.empty()) {
        if (ui::Element* target = document->QuerySelector(options.scroll_to)) {
          target->ScrollIntoView(true);
        } else {
          std::cerr << "nothing matches " << options.scroll_to << "\n";
        }
      }
      for (int frame = 0; frame < 6; ++frame) {
        draw();
        SDL_Delay(50);
      }
      std::cout << "ready" << std::endl;
      // Drawn until stdin closes (the script has taken its picture), at most a minute.
      std::atomic<bool> done{false};
      std::thread wait([&done]() {
        std::string line;
        while (std::getline(std::cin, line)) {
        }
        done = true;
      });
      wait.detach();
      for (int k = 0; k < 600 && !done; ++k) {
        draw();
        SDL_Delay(100);
      }
    }
  }
  view::DataModelHost::Instance().Clear();
  ui::Shutdown();
  Backend::Shutdown();
  platform::IAssetLocator::SetInstance(nullptr);
  return status;
}
