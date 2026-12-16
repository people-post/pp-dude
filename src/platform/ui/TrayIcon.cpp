#include "platform/ui/TrayIcon.h"

#include "platform/IAssetLocator.h"

#include <utility>

#if UI_SDL_VERSION_MAJOR >= 3
#include <SDL3_image/SDL_image.h>
#include <SDL3/SDL.h>
#include "platform/types/Names.h"
#endif

namespace pp::dude::platform {

TrayIcon::TrayIcon(std::unique_ptr<ITrayBackend> backend) : backend_(std::move(backend)) {}

TrayIcon::~TrayIcon() {
  Stop();
}

bool TrayIcon::Start(const TrayMenuSpec& spec) {
  if (available_) {
    return true;
  }
  available_ = backend_ && backend_->Create(spec);
  return available_;
}

void TrayIcon::Stop() {
  if (available_ && backend_) {
    backend_->Destroy();
  }
  available_ = false;
}

#if UI_SDL_VERSION_MAJOR >= 3
namespace {

// The shell scales the icon down to 16-32px; a small surface keeps the file the Linux indicator reads small too.
constexpr int kTrayIconPx = 64;

SDL_Surface* LoadTrayIcon(const std::string& icon_asset) {
  SDL_Surface* surface = IMG_Load(IAssetLocator::Instance().Resolve(icon_asset).c_str());
  if (surface != nullptr && (surface->w > kTrayIconPx || surface->h > kTrayIconPx)) {
    if (SDL_Surface* scaled = SDL_ScaleSurface(surface, kTrayIconPx, kTrayIconPx, SDL_SCALEMODE_LINEAR)) {
      SDL_DestroySurface(surface);
      surface = scaled;
    }
  }
  return surface;
}

void SDLCALL RunCallback(void* userdata, SDL_TrayEntry* /*entry*/) {
  const auto* callback = static_cast<const std::function<void()>*>(userdata);
  if (callback != nullptr && *callback) {
    (*callback)();
  }
}

class SdlTrayBackend final : public ITrayBackend {
public:
  explicit SdlTrayBackend(std::string icon_asset) : icon_asset_(std::move(icon_asset)) {}
  ~SdlTrayBackend() override { Destroy(); }

  bool Create(const TrayMenuSpec& spec) override {
    Destroy();
    on_show_ = spec.on_show;
    on_quit_ = spec.on_quit;
    SDL_Surface* icon = LoadTrayIcon(icon_asset_);
    if (icon == nullptr) {
      return false;
    }
    tray_ = SDL_CreateTray(icon, spec.tooltip.c_str()); // the tray keeps its own copy of the pixels
    SDL_DestroySurface(icon);
    if (tray_ == nullptr) {
      return false;
    }
    SDL_TrayMenu* menu = SDL_CreateTrayMenu(tray_);
    SDL_TrayEntry* show = nullptr;
    SDL_TrayEntry* quit = nullptr;
    if (menu != nullptr) {
      show = SDL_InsertTrayEntryAt(menu, -1, spec.show_label.c_str(), SDL_TRAYENTRY_BUTTON);
      quit = SDL_InsertTrayEntryAt(menu, -1, spec.quit_label.c_str(), SDL_TRAYENTRY_BUTTON);
    }
    if (show == nullptr || quit == nullptr) {
      Destroy();
      return false;
    }
    SDL_SetTrayEntryCallback(show, RunCallback, &on_show_);
    SDL_SetTrayEntryCallback(quit, RunCallback, &on_quit_);
    return true;
  }

  void Destroy() override {
    if (tray_ != nullptr) {
      SDL_DestroyTray(tray_);
      tray_ = nullptr;
    }
  }

private:
  std::string icon_asset_;
  SDL_Tray* tray_ = nullptr;
  std::function<void()> on_show_;
  std::function<void()> on_quit_;
};

} // namespace

std::unique_ptr<ITrayBackend> MakeSdlTrayBackend(const std::string& icon_asset) {
  return std::make_unique<SdlTrayBackend>(icon_asset);
}
#else
std::unique_ptr<ITrayBackend> MakeSdlTrayBackend(const std::string& /*icon_asset*/) {
  return nullptr;
}
#endif

} // namespace pp::dude::platform
