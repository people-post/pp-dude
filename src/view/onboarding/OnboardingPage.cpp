#include "view/onboarding/OnboardingPage.h"

#include "view/ViewCatalog.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Event.h>

#include <utility>

namespace pp::dude::view {

OnboardingPage::OnboardingPage(OnboardingActions actions) : actions_(std::move(actions)) {}

void OnboardingPage::BindMount(std::function<void(const std::string& body)> mount) {
  mount_ = std::move(mount);
}

bool OnboardingPage::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "onboarding", [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("step", &step_key_);
    ctor.Bind("nickname", &nickname_);
    ctor.Bind("error", &error_);
    ctor.Bind("busy", &busy_);
    ctor.Bind("name_blank", &name_blank_);
    ctor.BindEventCallback(
        "onboarding_name_changed", [this](ui::DataModelHandle, ui::Event& ev, const ui::VariantList&) {
          // The change event runs before data-value has copied the field into nickname_ (it is
          // one keystroke behind), so the new text is read from the event itself.
          name_blank_ = OnboardingNameIsBlank(std::string(ev.GetParameter<ui::String>("value", nickname_).c_str()));
          Dirty("name_blank");
        });
    ctor.BindEventCallback("onboarding_register", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (actions_.register_name) {
        actions_.register_name();
      }
    });
    ctor.BindEventCallback("onboarding_back", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (actions_.back) {
        actions_.back();
      }
    });
  });
}

void OnboardingPage::Show(const OnboardingStep step) {
  step_key_ = OnboardingStepKey(step);
  if (mount_) {
    mount_(ViewCatalog::LoadBody("onboarding"));
  }
  DirtyAll();
}

void OnboardingPage::Hide() {
  if (mount_) {
    mount_(std::string());
  }
}

void OnboardingPage::SetNickname(const std::string& nickname) {
  nickname_ = nickname.c_str();
  name_blank_ = OnboardingNameIsBlank(nickname);
  Dirty("nickname");
  Dirty("name_blank");
}

void OnboardingPage::ShowError(const std::string& text) {
  error_ = text.c_str();
  Dirty("error");
}

void OnboardingPage::SetBusy(const bool busy) {
  busy_ = busy;
  Dirty("busy");
}

void OnboardingPage::Dirty(const char* key) {
  DataModelHost::Instance().Dirty("onboarding", key);
}

void OnboardingPage::DirtyAll() {
  for (const char* key : {"step", "nickname", "error", "busy", "name_blank"}) {
    Dirty(key);
  }
}

} // namespace pp::dude::view
