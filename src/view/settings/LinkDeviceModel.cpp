#include "view/settings/LinkDeviceModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

LinkDeviceModel::LinkDeviceModel(LinkDeviceActions actions) : actions_(std::move(actions)) {}

void LinkDeviceModel::Bind(ui::DataModelConstructor& ctor) {
  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  ctor.BindEventCallback("link_scan_offer", call(actions_.scan_offer));
  ctor.BindEventCallback("link_paste_offer", call(actions_.paste_offer));
  ctor.BindEventCallback("send_link_reply", DataEventAt([this](ui::Event& ev) {
                           if (actions_.send_reply) {
                             actions_.send_reply(TapRectOf(ev));
                           }
                         }));
  ctor.BindEventCallback("clear_link_reply", call(actions_.clear_reply));
  ctor.BindEventCallback("toggle_link_reply_more", DataEvent<>([this]() {
                           // "Can't scan?": the helper lines and Send stay open from here.
                           SetMore(true);
                           if (actions_.more) {
                             actions_.more();
                           }
                         }));
  ctor.BindEventCallback("open_link_reply_qr", call(actions_.open_qr));
  ctor.Bind("link_reply_code", &reply_code_);
  ctor.Bind("link_reply_more", &reply_more_);
  ctor.Bind("link_reply_shown", &reply_shown_);
  ctor.Bind("link_reply_qr_rml", &reply_qr_rml_);
  ctor.Bind("link_qr_side", &qr_side_);
  ctor.Bind("link_can_scan", &can_scan_);
  ctor.Bind("link_can_share", &can_share_);
  ctor.Bind("move_valid_label", &valid_label_);
}

void LinkDeviceModel::SetPage(const std::string& valid_label, const bool can_scan, const bool can_share) {
  valid_label_ = valid_label;
  can_scan_ = can_scan;
  can_share_ = can_share;
  DataModelHost& model = DataModelHost::Instance();
  model.Dirty("settings", "move_valid_label");
  model.Dirty("settings", "link_can_scan");
  model.Dirty("settings", "link_can_share");
}

void LinkDeviceModel::SetCanScan(const bool can_scan) {
  if (can_scan == can_scan_) {
    return;
  }
  can_scan_ = can_scan;
  DataModelHost::Instance().Dirty("settings", "link_can_scan");
}

void LinkDeviceModel::ShowReply(const std::string& qr_rml, const std::string& qr_side, const std::string& code) {
  reply_qr_rml_ = qr_rml;
  qr_side_ = qr_side;
  reply_shown_ = true;
  reply_code_ = code;
  SetMore(false);
  DataModelHost& model = DataModelHost::Instance();
  model.Dirty("settings", "link_reply_code");
  model.Dirty("settings", "link_reply_qr_rml");
  model.Dirty("settings", "link_qr_side");
  model.Dirty("settings", "link_reply_shown");
}

void LinkDeviceModel::ClearReply() {
  reply_code_.clear();
  reply_shown_ = false;
  reply_qr_rml_.clear();
  SetMore(false);
  DataModelHost& model = DataModelHost::Instance();
  model.Dirty("settings", "link_reply_code");
  model.Dirty("settings", "link_reply_shown");
  model.Dirty("settings", "link_reply_qr_rml");
}

void LinkDeviceModel::SetMore(const bool more) {
  reply_more_ = more;
  DataModelHost::Instance().Dirty("settings", "link_reply_more");
}

} // namespace pp::dude::view
