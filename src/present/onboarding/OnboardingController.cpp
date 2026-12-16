#include "present/onboarding/OnboardingController.h"
#include "view/ViewSystem.h"

#include "present/onboarding/RegistrationFailureText.h"
#include "common/Logger.h"

#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

std::string Trimmed(const std::string& text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return {};
  }
  const auto end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

} // namespace

OnboardingController::OnboardingController()
    : page_(OnboardingActions{
          .register_name = [this]() { OnRegister(); },
          .back = [this]() { OnBack(); },
      }) {}

void OnboardingController::BindPorts(OnboardingPorts ports) {
  ports_ = std::move(ports);
  page_.BindMount(ports_.mount);
}

bool OnboardingController::RegisterModel(ui::Context* context) {
  return page_.RegisterModel(context);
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
    page_.SetNickname(OnboardingNameFieldStart(page_.nickname()));
  }
  page_.ShowError("");
  busy_ = false;
  page_.SetBusy(false);
  active_ = true;
  page_.Show(start);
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
  page_.ShowError("");
  page_.Hide();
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
    page_.Hide();
  }
}

void OnboardingController::LoadIdentityFields() {
  if (!ports_.load_identity) {
    return;
  }
  const ProfileIdentityView view = ports_.load_identity();
  // A stored name replaces what the field holds; with none stored the field keeps it.
  const std::string typed = page_.nickname();
  page_.SetNickname(typed.empty() || !view.nickname.empty() ? view.nickname : typed);
}

void OnboardingController::Finish() {
  active_ = false;
  if (ports_.set_completed) {
    ports_.set_completed(true);
  }
  page_.Hide();
  if (ports_.on_registered) {
    ports_.on_registered();
  }
}

void OnboardingController::OnRegister() {
  if (busy_) {
    return;
  }
  const std::string nickname = Trimmed(page_.nickname());
  if (nickname.empty()) {
    page_.ShowError(ViewText("onboarding.name_required"));
    return;
  }
  if (!ports_.register_identity) {
    page_.ShowError(ViewText("onboarding.register_unavailable"));
    return;
  }
  page_.ShowError("");
  busy_ = true;
  page_.SetBusy(true);
  auto work = [register_identity = ports_.register_identity, nickname]() { return register_identity(nickname); };
  auto done = [this](Roe<void> result) {
    busy_ = false;
    page_.SetBusy(false);
    if (!result) {
      // The raw detail (English, technical) goes to the log; the page says what happened in plain words.
      logging::getLogger("Onboarding").warning << "Account setup failed: " << AppError::Log(result.error());
      page_.ShowError(ViewText(RegistrationFailureKey(result.error())));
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

} // namespace pp::dude::present
