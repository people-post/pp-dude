#include "view/settings/ProfileCardModel.h"

#include "view/DataEvent.h"
#include "view/QrSvg.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

ProfileCardModel::ProfileCardModel(ProfileCardActions actions) : actions_(std::move(actions)) {}

void ProfileCardModel::Bind(ui::DataModelConstructor& ctor) {
  ctor.Bind("profile_qr_svg_rml", &qr_svg_rml_);
  ctor.Bind("profile_show_qr", &show_qr_);
  ctor.Bind("profile_registering", &registering_);
  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  const auto call_at = [](const std::function<void(MenuAnchor)>& action) {
    return DataEventAt([&action](ui::Event& ev) {
      if (action) {
        action(MenuAnchorBelow(ev));
      }
    });
  };
  ctor.BindEventCallback("show_my_qr", call(actions_.show_my_qr));
  ctor.BindEventCallback("register_profile", call(actions_.register_profile));
  ctor.BindEventCallback("rotate_brief_llm_key", call(actions_.rotate_brief_llm_key));
  ctor.BindEventCallback("copy_profile_id", call(actions_.copy_id));
  ctor.BindEventCallback("tap_profile_avatar", call_at(actions_.tap_avatar));
  ctor.BindEventCallback("pick_profile_icon", call_at(actions_.pick_icon));
  ctor.BindEventCallback("clear_profile_icon", call(actions_.clear_icon));
  ctor.BindEventCallback("share_profile", DataEventAt([this](ui::Event& ev) {
                           if (actions_.share) {
                             actions_.share(TapRectOf(ev));
                           }
                         }));
  ctor.BindEventCallback("toggle_profile_qr", DataEvent<>([this]() {
                           show_qr_ = !show_qr_;
                           DataModelHost::Instance().Dirty("settings", "profile_show_qr");
                         }));
}

void ProfileCardModel::ShowInvite(const std::string& locator) {
  if (locator == qr_locator_) {
    return;
  }
  qr_locator_ = locator;
  auto qr = locator.empty() ? Roe<std::string>(std::string()) : QrSvgContent(locator);
  qr_svg_rml_ = qr ? qr.value() : "";
  DataModelHost::Instance().Dirty("settings", "profile_qr_svg_rml");
}

void ProfileCardModel::SetRegistering(const bool registering) {
  if (registering_ == registering) {
    return;
  }
  registering_ = registering;
  DataModelHost::Instance().Dirty("settings", "profile_registering");
}

} // namespace pp::dude::view
