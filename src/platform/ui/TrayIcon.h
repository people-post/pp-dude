#pragma once

#include <functional>
#include <memory>
#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** What the tray shows: a tooltip and a two-entry menu. The callbacks run on the UI thread. */
struct TrayMenuSpec {
  std::string tooltip;
  std::string show_label;
  std::string quit_label;
  std::function<void()> on_show;
  std::function<void()> on_quit;
};

/** The system tray behind TrayIcon. MakeSdlTrayBackend() is the real one; tests substitute a fake. */
class ITrayBackend {
public:
  virtual ~ITrayBackend() = default;
  /** False when there is no tray (Linux: no GTK / AppIndicator libraries or tray host); leaves nothing behind. */
  virtual bool Create(const TrayMenuSpec& spec) = 0;
  virtual void Destroy() = 0;
};

/**
 * A static tray icon with a "show" and a "quit" entry (Windows, Linux). A tray that cannot be created is not an error:
 * Available() stays false and the app keeps minimizing to the taskbar (CloseRequestPolicy.h). UI thread only.
 */
class TrayIcon {
public:
  explicit TrayIcon(std::unique_ptr<ITrayBackend> backend);
  ~TrayIcon();
  TrayIcon(const TrayIcon&) = delete;
  TrayIcon& operator=(const TrayIcon&) = delete;

  /** Creates the tray; true when it exists afterwards. A second call with a tray in place does nothing. */
  bool Start(const TrayMenuSpec& spec);
  void Stop();
  bool Available() const { return available_; }

private:
  std::unique_ptr<ITrayBackend> backend_;
  bool available_ = false;
};

/** SDL's tray API with the app icon (`icon_asset`, a path relative to the assets); null without SDL 3. */
std::unique_ptr<ITrayBackend> MakeSdlTrayBackend(const std::string& icon_asset);

} // namespace pp::dude::platform
