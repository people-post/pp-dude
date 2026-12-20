#pragma once

#include "present/types/Names.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/ShellNavigationPorts.h"

#include <functional>

namespace pp::dude::present {

/**
 * The wide layout's side slot for the ask-AI panel (AskAiEntry::Side): one view beside the chat, not a layer. An id
 * stands for it while it is open, so the panel opens and closes it as it does a sheet. The only writer of the chat
 * screen's ask_ai_side_open.
 *
 * UI thread.
 */
class AskAiSideSlot {
public:
  /** The id that stands for the slot (no layer id reaches it). */
  static constexpr int kLayerId = 1 << 30;

  AskAiSideSlot(const ShellNavigationPorts& navigation, ChatScreenState& chat) : navigation_(navigation), chat_(chat) {}

  /** The slot can show the panel: the layout has room beside the chat and the shell has the slot. */
  bool Available(bool side_panel_fits) const { return side_panel_fits && navigation_.open_ask_side != nullptr; }
  /** Opens the slot; `on_closed` runs when it closes, whoever closes it. kLayerId, or -1 when it did not open. */
  int Open(std::function<void()> on_closed);
  /** Closes the slot when `layer_id` stands for it (false: another layer, the caller closes that). */
  bool Close(int layer_id);
  /** The shell opened or closed the slot (its X, Escape, the top bar's button, a layout change). */
  void OnChanged(bool open);
  bool IsOpen() const { return layer_ >= 0; }
  /** `close` runs as the user's own close (the top bar's button): the composer takes the focus back. */
  void CloseAsUser(const std::function<void()>& close);

private:
  const ShellNavigationPorts& navigation_;
  ChatScreenState& chat_;
  int layer_ = -1;
  /** The close in progress is the user's (the top bar button), not a layout switch, a chat move or "Open in AI chat". */
  bool user_close_ = false;
  std::function<void()> on_closed_;
};

} // namespace pp::dude::present
