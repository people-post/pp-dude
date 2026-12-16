#include "present/scan/QrScanController.h"
#include "view/ViewSystem.h"

#include "view/UserFeedback.h"
#include "platform/ui/RmlUi_Backend.h"
#include "media/CameraCaptureOrientation.h"

#include "common/Logger.h"
#include "common/runtime/AppRuntime.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {
bool QrScanController::CanScan() const {
  return ScanOffered(ViewOnDesktop(), scanner_.CameraAvailable());
}

namespace {
logging::Logger& ScanLog() {
  static logging::Logger log = logging::getLogger("Gui.QrScan");
  return log;
}
} // namespace

QrScanController::QrScanController(MediaDeviceArbiter& devices, QrScanCameraPorts camera)
    : scanner_(devices),
      camera_(std::move(camera)),
      page_(ScanActions{
          .cancel = [this]() { Close(); },
          .retry = [this]() { BeginCapture(); },
          .show_my_qr =
              [this]() {
                Close();
                if (show_my_qr_) {
                  show_my_qr_();
                }
              },
          .dismissed = [this]() { OnDismissed(); },
      }) {
  if (!camera_.state) {
    camera_.state = []() { return CameraPermissionState(); };
  }
  if (!camera_.request) {
    camera_.request = [](std::function<void(bool)> done) { RequestCameraPermission(std::move(done)); };
  }
  if (!camera_.post_ui) {
    camera_.post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); };
  }
  // A real trip to the background closes the scanner (the camera is not kept on behind the app). The OS camera
  // prompt does this too, which is why Open asks before it pushes the page.
  background_listener_ = AppLifecycle::AddBackgroundListener([this]() { Close(); });
  foreground_listener_ = AppLifecycle::AddForegroundListener([this]() {
    if (!on_foreground_) {
      return;
    }
    // Out of the lifecycle callback: the page is pushed from the UI loop, like any other tap.
    camera_.post_ui([this, alive = alive_]() {
      if (!*alive || !AppLifecycle::IsForeground()) {
        return;
      }
      if (auto next = std::exchange(on_foreground_, nullptr)) {
        next();
      }
    });
  });
}

QrScanController::~QrScanController() {
  *alive_ = false;
  AppLifecycle::RemoveListener(background_listener_);
  AppLifecycle::RemoveListener(foreground_listener_);
  scanner_.Shutdown();
}

void QrScanController::BindShellNavigation(ShellNavigationPorts ports) {
  page_.BindShellNavigation(std::move(ports));
}
void QrScanController::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  page_.BindFlowCoordinator(std::move(ports));
}
void QrScanController::BindShowMyQr(std::function<void()> show_my_qr) {
  show_my_qr_ = std::move(show_my_qr);
  page_.SetCanShowMyQr(static_cast<bool>(show_my_qr_));
}

bool QrScanController::RegisterModel(ui::Context* context) {
  return page_.RegisterModel(context);
}

void QrScanController::Open(QrScanResultCallback on_result, std::function<void()> on_closed) {
  ScanLog().info << "Open requested (camera permission " << static_cast<int>(camera_.state()) << ")";
  Close();
  const auto ignored = [&on_closed](const char* why) {
    ScanLog().warning << "Open ignored: " << why;
    if (on_closed) {
      on_closed(); // this request ends here; one still waiting (the permission prompt) keeps its own
    }
  };
  if (!page_.CanOpen()) {
    ignored("push_layer is not bound");
    return;
  }
  if (!on_result) {
    ignored("empty result callback");
    return;
  }
  if (!AppLifecycle::IsForeground()) {
    ignored("app is not in the foreground");
    return;
  }
  // A newer tap takes over: whatever an older tap left waiting (a late permission answer, a stored "when the app is
  // active again") belongs to an abandoned request and must not run after this one.
  awaiting_permission_ = nullptr;
  on_foreground_ = nullptr;
  EndWithoutResult();
  on_closed_ = std::move(on_closed);
  switch (camera_.state()) {
    case CameraPermission::Granted:
      Present(std::move(on_result));
      return;
    case CameraPermission::Denied:
      UserFeedback::Fail(ViewText("scan.camera_denied"));
      EndWithoutResult();
      return;
    case CameraPermission::NotDetermined:
      break;
  }
  awaiting_permission_ = std::move(on_result);
  if (asking_) {
    return; // the prompt is already up: its answer serves this tap
  }
  asking_ = true;
  ScanLog().info << "Asking for the camera permission before the scan page";
  camera_.request([post_ui = camera_.post_ui, alive = alive_, this](const bool granted) {
    post_ui([alive, this, granted]() {
      if (*alive) {
        OnCameraAnswer(granted);
      }
    });
  });
}

void QrScanController::OnCameraAnswer(const bool granted) {
  asking_ = false;
  auto on_result = std::exchange(awaiting_permission_, nullptr);
  if (!on_result) {
    return; // shut down meanwhile
  }
  ScanLog().info << "Camera permission answered: " << (granted ? "granted" : "refused");
  std::function<void()> next;
  if (granted) {
    next = [this, on_result = std::move(on_result)]() mutable { Present(std::move(on_result)); };
  } else {
    next = [this]() {
      UserFeedback::Fail(ViewText("scan.camera_denied"));
      EndWithoutResult();
    };
  }
  // The answer may land before the app is active again (iOS hands it over while its prompt is going away): the page
  // then opens on the next foreground transition rather than being dropped.
  if (AppLifecycle::IsForeground()) {
    next();
  } else {
    on_foreground_ = std::move(next);
  }
}

void QrScanController::Present(QrScanResultCallback on_result) {
  CloseSurface();
  if (!page_.CanOpen()) {
    EndWithoutResult();
    return;
  }
  // The result is set before the page takes the modal slot: a dismissal at once still finds the request.
  on_result_ = std::move(on_result);
  if (!page_.Open()) {
    ScanLog().warning << "Open ignored: push_layer returned no layer";
    on_result_ = nullptr;
    EndWithoutResult();
    return;
  }
  BeginCapture();
}

void QrScanController::BeginCapture() {
  page_.ShowStatus(ViewText("scan.opening"), false);
  // iOS preview is portrait-locked; scanning need not start the call's gravity sensor.
  const int rotation = page_.Registered() && !CameraRotationFollowsDevice() ? CameraDisplayRotationDegrees() : 0;
  // A computer shows the whole frame in a window-sized layer (ElementScanPreview); the decoder is not told.
  scanner_.Start(rotation, ViewOnDesktop());
}

const char* ScanErrorTextKey(const QrScanner::ErrorKind kind) {
  switch (kind) {
    case QrScanner::ErrorKind::PermissionDenied:
      return "scan.camera_denied";
    case QrScanner::ErrorKind::CameraBusy:
      return "scan.camera_busy";
    case QrScanner::ErrorKind::None:
    case QrScanner::ErrorKind::Other:
      break;
  }
  return "scan.camera_error";
}

void QrScanController::OnDismissed() {
  const bool pending = static_cast<bool>(on_result_);
  scanner_.Stop();
  on_result_ = nullptr;
  if (pending) {
    EndWithoutResult();
  }
}

void QrScanController::Close() {
  const bool pending = static_cast<bool>(on_result_);
  CloseSurface();
  if (pending) {
    EndWithoutResult();
  }
}

void QrScanController::ShowLateHint(const std::string& text, const std::string& action_label,
                                    std::function<void()> on_action) {
  page_.ShowLateHint(text, action_label, std::move(on_action));
}

void QrScanController::SetDigitsLine(const std::string& text) {
  page_.SetDigitsLine(text);
}

void QrScanController::EndWithoutResult() {
  if (auto closed = std::exchange(on_closed_, nullptr)) {
    closed();
  }
}

void QrScanController::CloseSurface() {
  scanner_.Stop();
  on_result_ = nullptr;
  page_.Close();
}

void QrScanController::Tick() {
  if (!IsOpen()) {
    return;
  }
#if UI_SDL_VERSION_MAJOR >= 3
  if (auto* window = Backend::GetWindow();
      window && (SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0) {
    Close();
    return;
  }
#endif
  auto update = scanner_.Poll();
  if (!update.error.empty()) {
    // Hint from the diagnosed cause, never a blanket "check permissions".
    page_.ShowStatus(ViewText(ScanErrorTextKey(update.error_kind)), true);
  }
  if (update.text) {
    auto done = std::move(on_result_);
    on_result_ = nullptr;
    on_closed_ = nullptr; // a text came: this request is answered
    Close();
    if (done) {
      done(std::move(*update.text));
    }
    return;
  }
  if (update.preview && page_.Registered()) {
    page_.ShowStatusText(ViewText("scan.hint"));
    page_.ShowFrame(update.preview->width, update.preview->height, std::move(update.preview->rgba),
                    update.mirror_preview);
  }
}

void QrScanController::NotifyFrameEnd() {
  page_.RequestNextFrame();
}

void QrScanController::Shutdown() {
  awaiting_permission_ = nullptr;
  on_foreground_ = nullptr;
  on_closed_ = nullptr; // the callers are going too: nothing is told
  Close();
  scanner_.Shutdown();
}

} // namespace pp::dude::present
