#include "present/chat/AskAiSideSlot.h"

#include "view/shell/DataModelHost.h"

#include <utility>

namespace pp::dude::present {

int AskAiSideSlot::Open(std::function<void()> on_closed) {
  if (!navigation_.open_ask_side || !navigation_.open_ask_side()) {
    return -1;
  }
  on_closed_ = std::move(on_closed);
  layer_ = kLayerId;
  chat_.ask_ai_side_open = true;
  DataModelHost::Instance().Dirty("chat", "ask_ai_side_open");
  return layer_;
}

void AskAiSideSlot::OnChanged(const bool open) {
  chat_.ask_ai_side_open = open;
  DataModelHost::Instance().Dirty("chat", "ask_ai_side_open");
  if (!open && layer_ >= 0) {
    layer_ = -1;
    if (auto closed = std::move(on_closed_)) {
      on_closed_ = nullptr;
      closed(); // the panel hears it closed, whoever closed it (its X, Escape, the top bar's button, a layout change)
    }
  }
}

bool AskAiSideSlot::Close(const int layer_id) {
  if (layer_id < 0 || layer_id != layer_) {
    return false;
  }
  if (navigation_.close_ask_side) {
    navigation_.close_ask_side(user_close_); // OnChanged(false) tells the panel
  }
  return true;
}

void AskAiSideSlot::CloseAsUser(const std::function<void()>& close) {
  user_close_ = true;
  close();
  user_close_ = false;
}

} // namespace pp::dude::present
