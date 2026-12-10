#include "gui/onboarding/OnboardingController.h"

#include "gui/onboarding/RegistrationFailureText.h"
#include "common/Logger.h"

#include "lib/ui/ViewCatalog.h"
#include "foundation/i18n/LocalizationService.h"
#include "gui/shell/DataModelHost.h"
#include "common/PbrCompat.h"

#include <ui/data/DataModelHandle.h>

namespace pbr {

namespace {

OnboardingController* g_instance = nullptr;

std::string Trimmed(const std::string& text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return {};
  }
  const auto end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

} // namespace

OnboardingController& OnboardingController::Instance() {
  return *g_instance;
}

void OnboardingController::InstallInstance(OnboardingController& controller) {
  g_instance = &controller;
}

void OnboardingController::ClearInstance() {
  g_instance = nullptr;
}

void OnboardingController::BindPorts(OnboardingPorts ports) {
  ports_ = std::move(ports);
}

bool OnboardingController::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "onboarding", [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("step", &step_key_);
    ctor.Bind("nickname", &nickname_);
    ctor.Bind("error", &error_);
    ctor.Bind("busy", &busy_);
    ctor.Bind("name_blank", &name_blank_);
    ctor.BindEventCallback("onboarding_name_changed", &OnboardingController::NameChangedCallback);
    ctor.BindEventCallback("onboarding_register", &OnboardingController::RegisterCallback);
    ctor.BindEventCallback("onboarding_back", &OnboardingController::BackCallback);
  });
}

bool OnboardingController::Start() {
  if (active_) {
    return true;
  }
  if (!ports_.load_identity || !ports_.mount) {
    return false;
  }
  const ProfileIdentityView view = ports_.load_identity();
  OnboardingFacts facts;
  facts.identity_ready = view.ready;
  facts.registered = view.registered == "yes";
  const OnboardingStep start = OnboardingStartStep(facts);
  if (start == OnboardingStep::None) {
    logging::getLogger("Onboarding").warning << "New account page refused (ready=" << facts.identity_ready
                                             << " registered=" << facts.registered << ")";
    return false;
  }
  LoadIdentityFields();
  if (start == OnboardingStep::Name) {
    nickname_ = OnboardingNameFieldStart(nickname_.c_str()).c_str();
    name_blank_ = OnboardingNameIsBlank(nickname_.c_str());
  }
  error_.clear();
  busy_ = false;
  active_ = true;
  ShowStep(start);
  return true;
}

void OnboardingController::MarkDoneIfRegistered() {
  if (!ports_.load_identity) {
    return;
  }
  const ProfileIdentityView view = ports_.load_identity();
  const bool completed = ports_.is_completed && ports_.is_completed();
  if (view.ready && view.registered == "yes" && !completed && ports_.set_completed) {
    ports_.set_completed(true);
  }
}

void OnboardingController::OnBack() {
  if (!active_ || busy_) {
    return; // a registration under way finishes first
  }
  active_ = false;
  step_ = OnboardingStep::None;
  error_.clear();
  Mount();
  if (ports_.on_back) {
    ports_.on_back();
  }
}

void OnboardingController::MarkCompleted() {
  if (ports_.set_completed) {
    ports_.set_completed(true);
  }
  if (active_) {
    active_ = false;
    Mount();
  }
}

void OnboardingController::LoadIdentityFields() {
  if (!ports_.load_identity) {
    return;
  }
  const ProfileIdentityView view = ports_.load_identity();
  if (nickname_.empty() || !view.nickname.empty()) {
    nickname_ = view.nickname.c_str();
  }
  name_blank_ = OnboardingNameIsBlank(nickname_.c_str());
}

void OnboardingController::ShowStep(const OnboardingStep step) {
  step_ = step;
  step_key_ = OnboardingStepKey(step);
  Mount();
  DirtyAll();
}

void OnboardingController::Mount() {
  if (!ports_.mount) {
    return;
  }
  ports_.mount(active_ ? ViewCatalog::LoadBody("onboarding") : std::string());
}

void OnboardingController::DirtyAll() {
  auto& host = DataModelHost::Instance();
  for (const char* key : {"step", "nickname", "error", "busy", "name_blank"}) {
    host.Dirty("onboarding", key);
  }
}

void OnboardingController::Finish() {
  active_ = false;
  step_ = OnboardingStep::None;
  if (ports_.set_completed) {
    ports_.set_completed(true);
  }
  Mount();
  if (ports_.on_registered) {
    ports_.on_registered();
  }
}

void OnboardingController::OnRegister() {
  if (busy_) {
    return;
  }
  const std::string nickname = Trimmed(nickname_.c_str());
  if (nickname.empty()) {
    error_ = Tr("onboarding.name_required").c_str();
    DirtyAll();
    return;
  }
  if (!ports_.register_identity) {
    error_ = Tr("onboarding.register_unavailable").c_str();
    DirtyAll();
    return;
  }
  error_.clear();
  busy_ = true;
  DirtyAll();
  auto work = [register_identity = ports_.register_identity, nickname]() { return register_identity(nickname); };
  auto done = [this](Roe<void> result) {
    busy_ = false;
    if (!result) {
      // The raw detail (English, technical) goes to the log; the page says what happened in plain words.
      logging::getLogger("Onboarding").warning << "Account setup failed: " << AppError::Log(result.error());
      error_ = Tr(RegistrationFailureKey(result.error())).c_str();
      DirtyAll();
      return;
    }
    // Registered: the app goes on (Me → Profile with the QR code and Account ID, or what waited for the account).
    Finish();
  };
  if (ports_.run_heavy) {
    ports_.run_heavy(std::move(work), std::move(done));
  } else {
    done(work());
  }
}

void OnboardingController::NameChangedCallback(ui::DataModelHandle /*model*/, ui::Event& ev,
                                               const ui::VariantList& /*args*/) {
  OnboardingController& self = Instance();
  // The change event runs before data-value has copied the field into nickname_ (it is one keystroke behind), so
  // the new text is read from the event itself.
  self.name_blank_ = OnboardingNameIsBlank(std::string(ev.GetParameter<ui::String>("value", self.nickname_).c_str()));
  DataModelHost::Instance().Dirty("onboarding", "name_blank");
}

void OnboardingController::RegisterCallback(ui::DataModelHandle /*model*/, ui::Event& /*ev*/,
                                            const ui::VariantList& /*args*/) {
  Instance().OnRegister();
}

void OnboardingController::BackCallback(ui::DataModelHandle /*model*/, ui::Event& /*ev*/,
                                        const ui::VariantList& /*args*/) {
  Instance().OnBack();
}

} // namespace pbr
