// The fresh-install PIN gate's paths that bring an existing account (multi-device M023, M027): linking to the main
// device (this device's offer as a QR code, the main device's reply scanned or pasted) and the recovery phrase share the
// PIN steps, then go to their own completion.
#include "present/PinGateController.h"

#include "core/crypto/PinDefaults.h"
#include "core/error/AppError.h"
#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include "core/crypto/CryptoConstants.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/crypto/ProfileUnlockGate.h"

#include <filesystem>

#include <cctype>
#include <chrono>
#include <cstdint>

#include <optional>
#include <random>
#include <string>
#include <tuple>
#include "common/PbrCompat.h"

namespace pp::dude::present {
namespace {

class PinGateControllerTest : public ::testing::Test {
protected:
  void SetUp() override {
    // The messages come from the catalog; load it here so the tests do not depend on which test ran first.
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ShellPinGatePorts shell;
    shell.apply_pin_gate = [this](const PinGateState& state) { shown_ = state; };
    shell.pin_gate_snapshot = [this]() {
      PinGateState typed = shown_;
      typed.link_payload = typed_payload_.c_str();
      typed.payload_hidden = payload_hidden_;
      typed.link_payload_full = hidden_full_.c_str();
      if (field_pin_) {
        typed.pin = field_pin_->c_str(); // typed in the field (field mode only: the pad has none)
      }
      if (field_confirm_) {
        typed.pin_confirm = field_confirm_->c_str();
      }
      return typed;
    };
    shell.remount_pin_gate = [this]() { ++remounts_; };
    shell.show_toast = [this](const std::string& message) { toasts_.push_back(message); };
    shell.clear_clipboard_if_equals = [this](const std::string& text) { cleared_clipboard_.push_back(text); };
    controller_.BindShellPinGate(std::move(shell));
    PinGateKeypadPorts keypad;
    keypad.keypad_available = [this]() { return keypad_available_; };
    keypad.pin_digits = [this]() { return pin_digits_; };
    keypad.biometric_kind = [this]() { return biometric_kind_; };
    controller_.BindKeypad(std::move(keypad));
    UnlockGateCompletePorts complete;
    complete.complete_phrase_restore = [this](const SecretText& pin, const SecretText& phrase, bool is_default,
                                              const std::vector<std::string>& saved_copies) {
      phrase_restore_ = std::make_tuple(pin.Reveal(), phrase.Reveal(), is_default);
      saved_copies_ = saved_copies;
    };
    complete.pick_saved_copy = [this](std::function<void(std::string, std::optional<std::string>)> picked) {
      picked(pick_name_, pick_text_);
    };
    complete.complete_link_device = [this](const SecretText& pin, const std::string& bundle, bool is_default) {
      link_ = std::make_tuple(pin.Reveal(), bundle, is_default);
    };
    complete.begin_link_offer = [this]() -> Roe<LinkOfferDisplay> {
      ++offers_;
      return LinkOfferDisplay{.qr_svg = "<rect/>", .text = "pp-browser-link-offer:AQ", .code = "0427"};
    };
    complete.forget_link_offer = [this]() { ++forgotten_; };
    complete.close_link_scan = [this]() { ++scan_closes_; };
    complete.show_scan_late_hint = [this](const std::string& text, const std::string& label,
                                          std::function<void()> on_action) {
      late_hint_ = text;
      late_hint_label_ = label;
      late_hint_action_ = std::move(on_action);
      ++late_hints_;
    };
    complete.link_camera_first = [this]() { return camera_first_; };
    complete.open_qr_full = [this](const std::string& svg, const std::string& digits, std::function<void()> on_closed) {
      ++qr_full_opens_;
      if (!qr_full_can_open_) {
        return false;
      }
      qr_full_ = std::make_pair(svg, digits);
      qr_full_closed_ = std::move(on_closed);
      return true;
    };
    complete.set_scan_digits = [this](const std::string& line) { scan_digits_.push_back(line); };
    complete.close_qr_full = [this]() {
      ++qr_full_closes_;
      qr_full_.reset();
    };
    complete.scan_link_reply = [this](std::function<void(std::string)> done, std::function<void()> closed) {
      scan_done_ = std::move(done);
      scan_closed_ = std::move(closed);
    };
    complete.complete_with_pin = [this](const SecretText& pin, const bool create_mode) {
      typed_pin_ = pin.Reveal();
      typed_create_ = create_mode;
      ++completes_;
    };
    complete.complete_with_default_pin = [this]() { ++default_pin_completes_; };
    complete.use_device_pin_instead = [this]() { ++use_pin_instead_; };
    complete.try_biometric = [this]() { ++biometric_tries_; };
    controller_.BindGateComplete(std::move(complete));
    // Each reading of the clock a second later: a choice is never "the same tap again" unless a test says so.
    controller_.SetClockForTest([this]() { return clock_ += std::chrono::seconds(1); });
  }

  std::chrono::steady_clock::time_point clock_{};

  PinGateController controller_;
  PinGateState shown_;
  std::string typed_payload_;
  std::vector<std::string> toasts_;
  /** The first 24 words of the list, as one phrase (cells 1..24 in order). */
  static std::string TwentyFourWords() {
    return "abandon ability able about above absent absorb abstract absurd abuse access accident account accuse "
           "achieve "
           "acid acoustic acquire across act action actress actual adapt";
  }
  bool payload_hidden_ = false;
  std::string hidden_full_;
  std::optional<std::tuple<std::string, std::string, bool>> phrase_restore_;
  std::optional<std::tuple<std::string, std::string, bool>> link_;
  int offers_ = 0;
  int forgotten_ = 0;
  int scan_closes_ = 0;
  int late_hints_ = 0;
  std::string late_hint_;
  std::string late_hint_label_;
  std::function<void()> late_hint_action_;
  bool camera_first_ = true;
  std::optional<std::pair<std::string, std::string>> qr_full_;
  std::function<void()> qr_full_closed_;
  int qr_full_closes_ = 0;
  int qr_full_opens_ = 0;
  bool qr_full_can_open_ = true;
  std::vector<std::string> scan_digits_;
  std::vector<std::string> cleared_clipboard_;
  std::function<void(std::string)> scan_done_;
  std::function<void()> scan_closed_;
  std::vector<std::string> saved_copies_;
  std::string pick_name_;
  std::optional<std::string> pick_text_;
  std::optional<std::string> typed_pin_;
  bool typed_create_ = false;
  int completes_ = 0;
  int default_pin_completes_ = 0;
  int use_pin_instead_ = 0;
  int gate_cancels_ = 0;
  int remounts_ = 0;
  bool keypad_available_ = true; // a phone
  std::optional<int> pin_digits_;
  std::string biometric_kind_; // "": face / fingerprint unlock off
  int biometric_tries_ = 0;
  std::optional<std::string> field_pin_;
  std::optional<std::string> field_confirm_;

  void Keys(const std::string& digits) {
    for (const char c : digits) {
      controller_.OnKey(c - '0');
    }
  }
  std::string Pin() const { return shown_.pin.c_str(); }
  std::string Confirm() const { return shown_.pin_confirm.c_str(); }
  std::string ErrorText() const { return shown_.error.c_str(); }
  std::string Message() const { return shown_.message.c_str(); }
  void ShowCreate() {
    controller_.ShowChooser();
    controller_.OnSetPin();
    ASSERT_TRUE(shown_.create_mode);
  }

  // B2: settings' checks answer when the test says (the real one runs on a worker).
  std::vector<std::string> checked_;
  std::function<void(Roe<void>)> check_done_;
  int verified_ok_ = 0;
  std::vector<std::pair<std::string, std::string>> changes_;
  std::function<void(Roe<void>)> change_done_;
  PinGateCheck Check() {
    return [this](const SecretText& pin, std::function<void(Roe<void>)> done) {
      checked_.push_back(pin.Reveal());
      check_done_ = std::move(done);
    };
  }
  PinGateChange Change() {
    return [this](const SecretText& old_pin, const SecretText& new_pin, std::function<void(Roe<void>)> done) {
      changes_.emplace_back(old_pin.Reveal(), new_pin.Reveal());
      change_done_ = std::move(done);
    };
  }
  static pbr::Error WrongPin() { return AppError::Pin(Err::Pin::Generic, "Incorrect PIN or corrupt vault"); }
};

// PIN grace window: a call answered on a locked phone waits for the phone's unlock; the screen says so and offers the
// PIN instead of a PIN box. Off again: the unlock screen as before.
TEST_F(PinGateControllerTest, TheWaitingScreenOffersThePinInstead) {
  controller_.ShowUnlock();
  const std::string plain_message = shown_.message.c_str();
  ASSERT_TRUE(shown_.unlock_mode);
  EXPECT_FALSE(shown_.waiting_device_unlock);

  controller_.SetWaitingDeviceUnlock(true);
  EXPECT_TRUE(shown_.waiting_device_unlock);
  EXPECT_NE(std::string(shown_.message.c_str()), plain_message);

  controller_.OnSubmit();
  EXPECT_FALSE(typed_pin_) << "no PIN box while waiting";

  controller_.OnUsePinInstead();
  EXPECT_EQ(use_pin_instead_, 1);

  controller_.SetWaitingDeviceUnlock(false);
  EXPECT_FALSE(shown_.waiting_device_unlock);
  EXPECT_EQ(std::string(shown_.message.c_str()), plain_message);
  controller_.OnUsePinInstead();
  EXPECT_EQ(use_pin_instead_, 1) << "only while waiting";
}

TEST_F(PinGateControllerTest, WaitingNeedsTheUnlockScreen) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.SetWaitingDeviceUnlock(true);
  EXPECT_FALSE(shown_.waiting_device_unlock);
}

TEST_F(PinGateControllerTest, ThePhrasePathGoesStraightToTheWordsWithTheDefaultPin) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  EXPECT_FALSE(shown_.chooser_mode) << "no PIN question: the PIN is set later in Me > Security";
  ASSERT_TRUE(shown_.link_paste_mode);
  EXPECT_TRUE(shown_.phrase_flow) << "the words box, not the transfer-code box";

  controller_.OnSubmit();
  EXPECT_FALSE(phrase_restore_) << "nothing typed yet";
  ASSERT_EQ(toasts_.size(), 1u);
  EXPECT_EQ(toasts_.front(), "Word 1 is missing");

  controller_.OnPhrasePaste(TwentyFourWords());
  controller_.OnSubmit();
  ASSERT_TRUE(phrase_restore_);
  EXPECT_EQ(*phrase_restore_, std::make_tuple(std::string(kDefaultProfilePin), TwentyFourWords(), true));
  EXPECT_FALSE(link_);
}

TEST_F(PinGateControllerTest, ASavedCopyPickedOnThePhrasePageRidesWithTheWords) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste(TwentyFourWords());

  pick_name_ = "pp-account-2026-10-30.json"; // unreadable (no text): said, nothing kept
  controller_.OnUseSavedCopy();
  EXPECT_FALSE(std::string(shown_.error.c_str()).empty());
  EXPECT_TRUE(std::string(shown_.saved_copy_name.c_str()).empty());

  EXPECT_TRUE(toasts_.empty()) << "an unreadable file is an error on the page, not a pill";
  pick_text_ = "{\"format\":\"pp-browser-account-locker-file-v1\"}";
  controller_.OnUseSavedCopy();
  EXPECT_EQ(std::string(shown_.saved_copy_name.c_str()), pick_name_);
  ASSERT_EQ(toasts_.size(), 1u) << "the pick is said once, on the pill";
  EXPECT_EQ(toasts_.front(), Tr("pin.phrase_saved_copy_selected", {{"name", pick_name_}}));
  EXPECT_TRUE(std::string(shown_.error.c_str()).empty());
  EXPECT_EQ(std::string(shown_.phrase_cells.at(0).text.c_str()), "abandon") << "the words typed so far stay";

  controller_.OnSubmit();
  ASSERT_TRUE(phrase_restore_);
  EXPECT_EQ(saved_copies_, std::vector<std::string>{*pick_text_});
}

TEST_F(PinGateControllerTest, TheLinkPathTakesTheMainDevicesReply) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnCancel(); // no gate bound: stays; back to the fork the way the app does
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  EXPECT_FALSE(shown_.phrase_flow) << "leaving the phrase path forgot it";
  typed_payload_ = "pp-browser-link-reply:AQ";
  controller_.OnSubmit();
  ASSERT_TRUE(link_);
  EXPECT_FALSE(phrase_restore_);
}

// Both restore entries, on both forks, skip the PIN question: straight to their page with the app's default PIN (what
// "Just continue" used to give), recorded as the default; Back from the page asks the gate's Cancel (the fork again).
TEST_F(PinGateControllerTest, BothRestoreEntriesSkipThePinQuestionAndCompleteWithTheDefaultPin) {
  for (const IdentityForkMode mode : {IdentityForkMode::RestoreOnly, IdentityForkMode::Leftover}) {
    for (const bool phrase : {true, false}) {
      phrase_restore_.reset();
      link_.reset();
      controller_.ShowIdentityFork(mode);
      if (phrase) {
        controller_.OnIdentityPhrase();
      } else {
        controller_.OnIdentityLink();
      }
      if (mode == IdentityForkMode::Leftover) {
        controller_.OnForkConfirm(); // old data is cleared first, then the page
      }
      EXPECT_FALSE(shown_.chooser_mode) << "phrase=" << phrase;
      ASSERT_TRUE(shown_.link_paste_mode) << "phrase=" << phrase;
      EXPECT_EQ(shown_.phrase_flow, phrase);
      typed_payload_ = phrase ? TwentyFourWords() : "pp-browser-link-reply:AQ";
      if (phrase) {
        controller_.OnPhrasePaste(typed_payload_);
      }
      controller_.OnSubmit();
      const auto& done = phrase ? phrase_restore_ : link_;
      ASSERT_TRUE(done) << "phrase=" << phrase;
      EXPECT_EQ(*done, std::make_tuple(std::string(kDefaultProfilePin), typed_payload_, true)) << "phrase=" << phrase;
      EXPECT_EQ(phrase ? link_.has_value() : phrase_restore_.has_value(), false);
    }
  }
}

TEST_F(PinGateControllerTest, BackFromTheRestorePagesAsksTheGateToShowTheForkAgain) {
  UnlockGateCompletePorts complete;
  complete.cancel = [this]() { ++gate_cancels_; };
  controller_.BindGateComplete(std::move(complete));
  for (const bool phrase : {true, false}) {
    controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
    phrase ? controller_.OnIdentityPhrase() : controller_.OnIdentityLink();
    ASSERT_TRUE(shown_.link_paste_mode);
    const int before = gate_cancels_;
    controller_.OnCancel();
    EXPECT_EQ(gate_cancels_, before + 1) << "phrase=" << phrase;
  }
}

// M027: the link page shows this device's one-time offer (QR code and digits); "Scan" steps the gate aside for the
// camera and imports what it reads; nothing read brings the gate back; leaving the page wipes the key.
TEST_F(PinGateControllerTest, TheLinkPageShowsTheOfferAndScansTheReply) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  EXPECT_EQ(offers_, 1);
  EXPECT_EQ(std::string(shown_.link_offer_qr.c_str()), "<rect/>");
  EXPECT_EQ(std::string(shown_.link_offer_code.c_str()), "0427");
  EXPECT_TRUE(shown_.link_can_scan);

  controller_.OnScanReply();
  ASSERT_TRUE(scan_closed_);
  EXPECT_FALSE(shown_.active) << "the camera's page, not the gate";
  scan_closed_(); // cancelled: the gate as it was
  EXPECT_TRUE(shown_.active);
  EXPECT_TRUE(shown_.link_paste_mode);
  EXPECT_FALSE(link_);

  controller_.OnScanReply();
  ASSERT_TRUE(scan_done_);
  scan_done_(std::string("\x01reply", 6));
  ASSERT_TRUE(link_) << "what the camera read is imported at once";
  EXPECT_EQ(std::get<1>(*link_), std::string("\x01reply", 6));
  EXPECT_TRUE(shown_.active);

  EXPECT_EQ(forgotten_, 0);
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly); // back to the start
  EXPECT_EQ(forgotten_, 1) << "the one-time key goes with the page";
}

// The link page's Scan did nothing on every device: Application never filled the shell's port for it, and the test
// above calls OnScanReply() directly. Every action the shell can raise must reach the controller.
TEST_F(PinGateControllerTest, EveryShellActionIsWiredToTheController) {
  const PinGateActionPorts ports = MakePinGateActionPorts(controller_);
  EXPECT_TRUE(ports.on_submit);
  EXPECT_TRUE(ports.on_cancel);
  EXPECT_TRUE(ports.on_set_pin);
  EXPECT_TRUE(ports.on_use_default);
  EXPECT_TRUE(ports.on_identity_new);
  EXPECT_TRUE(ports.on_identity_link);
  EXPECT_TRUE(ports.on_identity_phrase);
  EXPECT_TRUE(ports.on_identity_back);
  EXPECT_TRUE(ports.on_fork_confirm);
  EXPECT_TRUE(ports.on_use_saved_copy);
  EXPECT_TRUE(ports.on_scan_reply) << "the link page's Scan";
  EXPECT_TRUE(ports.on_forgot_toggle);
  EXPECT_TRUE(ports.on_use_pin_instead);
  EXPECT_TRUE(ports.on_key);
  EXPECT_TRUE(ports.on_backspace);
  EXPECT_TRUE(ports.on_keypad_ok);
  EXPECT_TRUE(ports.on_use_text);
  EXPECT_TRUE(ports.on_use_keypad);
  EXPECT_TRUE(ports.on_biometric);
  EXPECT_TRUE(ports.on_use_pin);

  // And pressing it on the link page reaches the camera port.
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  ports.on_scan_reply();
  EXPECT_TRUE(scan_closed_) << "Scan on the link page opened the scan";
}

// "Scan" is offered only where a camera is listed; with none, only Paste is left.
TEST_F(PinGateControllerTest, ScanIsOfferedOnlyWithACamera) {
  bool camera = false;
  UnlockGateCompletePorts complete;
  complete.begin_link_offer = []() -> Roe<LinkOfferDisplay> {
    return LinkOfferDisplay{.qr_svg = "<rect/>", .text = "pp-browser-link-offer:AQ", .code = "0427"};
  };
  complete.scan_link_reply = [](std::function<void(std::string)>, std::function<void()>) {};
  complete.can_scan_link_reply = [&camera]() { return camera; };
  controller_.BindGateComplete(std::move(complete));
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  EXPECT_FALSE(shown_.link_can_scan) << "no camera listed";
  EXPECT_FALSE(std::string(shown_.link_valid.c_str()).empty());

  camera = true;
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityLink();
  EXPECT_TRUE(shown_.link_can_scan);
}

// --- The recovery-phrase page's 24 cells ---

TEST_F(PinGateControllerTest, ThePhrasePageHasTwentyFourEmptyNumberedCellsAndNoCaption) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  ASSERT_EQ(shown_.phrase_cells.size(), 24u);
  for (int i = 0; i < 24; ++i) {
    EXPECT_EQ(shown_.phrase_cells[static_cast<size_t>(i)].n, i + 1);
    EXPECT_TRUE(std::string(shown_.phrase_cells[static_cast<size_t>(i)].text.c_str()).empty());
    EXPECT_FALSE(shown_.phrase_cells[static_cast<size_t>(i)].bad);
  }
  EXPECT_TRUE(Message().empty()) << "a title only";
  EXPECT_EQ(std::string(shown_.title.c_str()), "Your recovery phrase");
}

TEST_F(PinGateControllerTest, TypingWordsMovesTheFocusAndPastingFillsFromTheCurrentCell) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhraseCellInput(0, "Abandon ");
  EXPECT_EQ(std::string(shown_.phrase_cells[0].text.c_str()), "abandon");
  EXPECT_EQ(shown_.phrase_focus, 1) << "one-shot: the shell is asked to focus cell 2";
  controller_.OnPhraseCellInput(1, "ability");
  EXPECT_EQ(shown_.phrase_focus, 1) << "an ordinary keystroke asks for nothing: what the shell last took stays";
  controller_.OnPhraseCellInput(4, "able about above");
  EXPECT_EQ(std::string(shown_.phrase_cells[4].text.c_str()), "able");
  EXPECT_EQ(std::string(shown_.phrase_cells[6].text.c_str()), "above");
  EXPECT_EQ(shown_.phrase_focus, 7);
  controller_.OnPhraseCellInput(7, "zzz");
  controller_.OnPhraseCellBlur(7);
  EXPECT_TRUE(shown_.phrase_cells[7].bad);
  controller_.OnPhraseCellInput(7, "zoo");
  EXPECT_FALSE(shown_.phrase_cells[7].bad) << "fixed: the mark goes";
}

TEST_F(PinGateControllerTest, TheButtonsPasteFillsFromTheCellUsedLastAndClearsNoOtherCell) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhraseCellInput(0, "zoo ");
  controller_.OnPhraseCellInput(1, "zone ");
  controller_.OnPhraseCellInput(9, "ab");
  controller_.OnPhraseCellFocus(4); // the cell focused last: the Paste button's tap then took the focus away
  controller_.OnPhraseCellBlur(4);
  controller_.OnPhrasePaste("able about above");
  EXPECT_EQ(std::string(shown_.phrase_cells[4].text.c_str()), "able");
  EXPECT_EQ(std::string(shown_.phrase_cells[5].text.c_str()), "about");
  EXPECT_EQ(std::string(shown_.phrase_cells[6].text.c_str()), "above");
  EXPECT_EQ(std::string(shown_.phrase_cells[0].text.c_str()), "zoo") << "cells before it are kept";
  EXPECT_EQ(std::string(shown_.phrase_cells[1].text.c_str()), "zone");
  EXPECT_EQ(std::string(shown_.phrase_cells[9].text.c_str()), "ab") << "and cells it does not write";
}

TEST_F(PinGateControllerTest, TheButtonsPasteWithNoCellUsedStartsAtTheFirst) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste("able about");
  EXPECT_EQ(std::string(shown_.phrase_cells[0].text.c_str()), "able");
  EXPECT_EQ(std::string(shown_.phrase_cells[1].text.c_str()), "about");
}

TEST_F(PinGateControllerTest, AKeyboardPasteFillsFromItsOwnCell) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhraseCellFocus(1);
  controller_.OnPhrasePaste("able about", 6); // Cmd/Ctrl+V in cell 7
  EXPECT_EQ(std::string(shown_.phrase_cells[6].text.c_str()), "able");
  EXPECT_EQ(std::string(shown_.phrase_cells[7].text.c_str()), "about");
  EXPECT_TRUE(std::string(shown_.phrase_cells[0].text.c_str()).empty());
}

TEST_F(PinGateControllerTest, ARestoreThatGoesThroughAfterTheButtonsPasteTakesTheTextOffTheClipboard) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste(TwentyFourWords());
  controller_.OnSubmit();
  ASSERT_TRUE(phrase_restore_);
  EXPECT_TRUE(cleared_clipboard_.empty()) << "not before it went through";
  controller_.Dismiss(); // the gate's success
  ASSERT_EQ(cleared_clipboard_.size(), 1u);
  EXPECT_EQ(cleared_clipboard_.front(), TwentyFourWords());
}

TEST_F(PinGateControllerTest, ARestoreThatGoesThroughAfterAKeyboardPasteTakesTheTextOffTheClipboard) {
  // Cmd/Ctrl+V in a cell: the shell's port decides whether the clipboard still holds these words.
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste(TwentyFourWords(), 0);
  controller_.OnSubmit();
  ASSERT_TRUE(phrase_restore_);
  EXPECT_TRUE(cleared_clipboard_.empty()) << "not before it went through";
  controller_.Dismiss(); // the gate's success
  ASSERT_EQ(cleared_clipboard_.size(), 1u);
  EXPECT_EQ(cleared_clipboard_.front(), TwentyFourWords());
}

TEST_F(PinGateControllerTest, AFailedOrAbandonedRestoreLeavesTheClipboardAlone) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste(TwentyFourWords());
  controller_.OnSubmit();
  controller_.ShowError("Storage is full"); // it did not go through
  controller_.Dismiss();
  EXPECT_TRUE(cleared_clipboard_.empty());
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste(TwentyFourWords(), 0);
  controller_.OnIdentityBack(); // left without a restore
  controller_.Dismiss();
  EXPECT_TRUE(cleared_clipboard_.empty());
}

TEST_F(PinGateControllerTest, ContinueWithGapsMarksAllShowsTheFirstOnThePillAndSendsNothing) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste("abandon zzz able");
  controller_.OnSubmit();
  EXPECT_FALSE(phrase_restore_);
  ASSERT_EQ(toasts_.size(), 1u);
  EXPECT_EQ(toasts_.back(), "Word 2 is not a recovery word");
  EXPECT_EQ(shown_.phrase_scroll, 1) << "the shell is asked to bring the first problem into view";
  EXPECT_TRUE(shown_.phrase_cells[1].bad);
  EXPECT_TRUE(shown_.phrase_cells[3].bad) << "empty cells are marked too";
  EXPECT_TRUE(shown_.phrase_cells[23].bad);
  EXPECT_FALSE(shown_.phrase_cells[0].bad);

  controller_.OnPhrasePaste(TwentyFourWords().substr(0, TwentyFourWords().rfind(' ')));
  controller_.OnSubmit();
  EXPECT_EQ(toasts_.back(), "Word 24 is missing");
}

TEST_F(PinGateControllerTest, TheSubmittedPhraseIsTwentyFourLowerCaseWordsOneSpaceApart) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  std::string shouted = TwentyFourWords();
  for (char& c : shouted) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  controller_.OnPhrasePaste(shouted);
  controller_.OnSubmit();
  ASSERT_TRUE(phrase_restore_);
  EXPECT_EQ(std::get<1>(*phrase_restore_), TwentyFourWords());
}

TEST_F(PinGateControllerTest, AChecksumFailureSaysSoOnThePillKeepsTheCellsAndMarksNone) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  controller_.OnPhrasePaste(TwentyFourWords());
  controller_.OnSubmit();
  ASSERT_TRUE(phrase_restore_);
  controller_.ShowError("the recovery phrase does not check out (a word is mistyped or out of order)");
  ASSERT_FALSE(toasts_.empty());
  EXPECT_EQ(toasts_.back(), "These 24 words don't match. Check them one by one against what you wrote down.");
  EXPECT_TRUE(std::string(shown_.error.c_str()).empty());
  for (int i = 0; i < 24; ++i) {
    EXPECT_FALSE(shown_.phrase_cells[static_cast<size_t>(i)].bad) << i;
    EXPECT_FALSE(std::string(shown_.phrase_cells[static_cast<size_t>(i)].text.c_str()).empty()) << i;
  }
  // Another failure keeps the cells too, and shows its own words.
  controller_.ShowError("Storage is full");
  EXPECT_EQ(std::string(shown_.error.c_str()), "Storage is full");
  EXPECT_EQ(std::string(shown_.phrase_cells[0].text.c_str()), "abandon");
}

TEST_F(PinGateControllerTest, TheCellsAreEmptiedOnBackOnSuccessAndOnLock) {
  const auto filled_again = [this]() {
    controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
    controller_.OnIdentityPhrase();
    controller_.OnPhrasePaste(TwentyFourWords());
    return std::string(shown_.phrase_cells[0].text.c_str()) == "abandon";
  };
  const auto empty = [this]() {
    controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
    controller_.OnIdentityPhrase();
    return std::string(shown_.phrase_cells.at(0).text.c_str()).empty() &&
           std::string(shown_.phrase_cells.at(23).text.c_str()).empty();
  };
  // Back: the cells go at once (the gate's own Cancel then shows the fork).
  ASSERT_TRUE(filled_again());
  controller_.OnCancel();
  controller_.OnSubmit();
  EXPECT_FALSE(phrase_restore_) << "nothing is left to send after Back";
  EXPECT_TRUE(empty());
  // Success: the gate is dismissed.
  ASSERT_TRUE(filled_again());
  controller_.Dismiss();
  EXPECT_TRUE(empty());
  // Lock (the unlock door replaces the page), sign-out / reset (the fork or the chooser replaces it).
  ASSERT_TRUE(filled_again());
  controller_.ShowUnlock();
  EXPECT_TRUE(empty());
  ASSERT_TRUE(filled_again());
  controller_.ShowChooser();
  EXPECT_TRUE(empty());
  ASSERT_TRUE(filled_again());
  controller_.ShowIdentityFork(IdentityForkMode::Leftover);
  EXPECT_TRUE(empty());
  // A failed submit keeps them (see AChecksumFailure...): a plain error does not empty them either.
  ASSERT_TRUE(filled_again());
  controller_.OnSubmit();
  controller_.ShowError("Storage is full");
  EXPECT_EQ(std::string(shown_.phrase_cells[5].text.c_str()), "absent");
}

// --- The new device's link page: two screens, the 15 minutes, the full-screen code, the camera's 30 seconds ---

class LinkPageTest : public PinGateControllerTest {
protected:
  void SetUp() override {
    PinGateControllerTest::SetUp();
    // A clock the test moves: nothing here waits for real time.
    controller_.SetClockForTest([this]() { return clock_; });
    controller_.SetLinkClockForTest([this]() {
      return static_cast<int64_t>(
          std::chrono::duration_cast<std::chrono::milliseconds>(clock_.time_since_epoch()).count());
    });
    controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
    clock_ += std::chrono::seconds(1);
    controller_.OnIdentityLink();
    ASSERT_TRUE(shown_.link_paste_mode);
  }
  void Wait(const std::chrono::seconds s) { clock_ += s; }
  static constexpr std::chrono::minutes kWindow{15};
};

TEST_F(LinkPageTest, TheFirstScreenHasTheCodeAndDigitsAndNoReplyState) {
  EXPECT_FALSE(shown_.link_screen2);
  EXPECT_FALSE(shown_.link_expired);
  EXPECT_FALSE(std::string(shown_.link_offer_qr.c_str()).empty());
  EXPECT_EQ(std::string(shown_.link_offer_code.c_str()), "0427");
  EXPECT_TRUE(Message().empty()) << "the page's own lines say what to do";
}

TEST_F(LinkPageTest, NextShowsTheReplyScreenAndOpensTheCameraWhereItComesFirst) {
  controller_.OnLinkNext();
  EXPECT_TRUE(shown_.link_screen2 || !shown_.active) << "the reply screen (the gate steps aside for the camera)";
  ASSERT_TRUE(scan_done_) << "the camera opened at once";
}

TEST_F(LinkPageTest, NextWithoutACameraFirstWaitsForTheScanButton) {
  camera_first_ = false;
  controller_.OnLinkNext();
  EXPECT_TRUE(shown_.link_screen2);
  EXPECT_FALSE(scan_done_) << "a desktop computer keeps its Scan button";
  controller_.OnScanReply();
  EXPECT_TRUE(scan_done_);
}

TEST_F(LinkPageTest, BackFromTheReplyScreenKeepsTheCodeAndTheDigitsWhenItIsStillValid) {
  camera_first_ = false;
  const std::string qr = shown_.link_offer_qr.c_str();
  const int offers = offers_;
  controller_.OnLinkNext();
  Wait(std::chrono::minutes(14));
  controller_.OnCancel();
  EXPECT_FALSE(shown_.link_screen2);
  EXPECT_FALSE(shown_.link_expired);
  EXPECT_EQ(std::string(shown_.link_offer_qr.c_str()), qr);
  EXPECT_EQ(std::string(shown_.link_offer_code.c_str()), "0427");
  EXPECT_EQ(offers_, offers) << "no new offer";
  EXPECT_EQ(gate_cancels_, 0) << "Back from screen 2 is a step back, not leaving the page";
}

TEST_F(LinkPageTest, ACodePastItsFifteenMinutesExpiresOnTheFirstScreenAndShowsNothingOfItself) {
  Wait(kWindow - std::chrono::seconds(1));
  controller_.Tick();
  EXPECT_FALSE(shown_.link_expired);
  Wait(std::chrono::seconds(1));
  controller_.Tick();
  EXPECT_TRUE(shown_.link_expired);
  EXPECT_TRUE(std::string(shown_.link_offer_qr.c_str()).empty());
  EXPECT_TRUE(std::string(shown_.link_offer_code.c_str()).empty());
  EXPECT_TRUE(std::string(shown_.link_offer_text.c_str()).empty());
  EXPECT_GE(forgotten_, 1) << "the one-time key is wiped";
}

TEST_F(LinkPageTest, MakeANewOneGivesAFreshCodeAndDigitsOnTheFirstScreen) {
  camera_first_ = false;
  controller_.OnLinkNext();
  Wait(kWindow);
  controller_.Tick();
  ASSERT_TRUE(shown_.link_expired);
  const int offers = offers_;
  controller_.OnLinkMakeNew();
  EXPECT_EQ(offers_, offers + 1);
  EXPECT_FALSE(shown_.link_expired);
  EXPECT_FALSE(shown_.link_screen2);
  EXPECT_FALSE(std::string(shown_.link_offer_qr.c_str()).empty());
  EXPECT_EQ(std::string(shown_.link_offer_code.c_str()), "0427");
  Wait(std::chrono::minutes(14));
  controller_.Tick();
  EXPECT_FALSE(shown_.link_expired) << "the new code has its own 15 minutes";
}

TEST_F(LinkPageTest, ACodeThatRanOutOnTheReplyScreenShowsTheExpiryAndClosesTheCamera) {
  controller_.OnLinkNext(); // the camera is open
  ASSERT_TRUE(scan_done_);
  Wait(kWindow);
  controller_.Tick();
  EXPECT_TRUE(shown_.active);
  EXPECT_TRUE(shown_.link_expired);
  EXPECT_EQ(scan_closes_, 1);
}

TEST_F(LinkPageTest, BackFromTheReplyScreenChecksTheExpiryFirst) {
  camera_first_ = false;
  controller_.OnLinkNext();
  Wait(kWindow + std::chrono::seconds(5)); // no Tick has run
  controller_.OnCancel();
  EXPECT_TRUE(shown_.link_expired);
  EXPECT_TRUE(std::string(shown_.link_offer_code.c_str()).empty());
}

TEST_F(LinkPageTest, TheFullScreenCodeOpensAndTheGateStepsAside) {
  controller_.OnOpenQr();
  ASSERT_TRUE(qr_full_);
  EXPECT_EQ(qr_full_->second, "0427");
  EXPECT_FALSE(shown_.active) << "the gate is out of the way of the layer";
  qr_full_closed_(); // the person closed it
  EXPECT_TRUE(shown_.active);
  EXPECT_FALSE(shown_.link_expired);
}

TEST_F(LinkPageTest, AnExpiryWithTheFullScreenCodeOpenClosesTheLayerFirst) {
  controller_.OnOpenQr();
  ASSERT_TRUE(qr_full_);
  Wait(kWindow);
  controller_.Tick();
  EXPECT_FALSE(qr_full_) << "closed by the page";
  EXPECT_GE(qr_full_closes_, 1);
  EXPECT_TRUE(shown_.active);
  EXPECT_TRUE(shown_.link_expired);
}

TEST_F(LinkPageTest, TheFullScreenCodeIsClosedWhenTheLinkPageGoesAway) {
  controller_.OnOpenQr();
  ASSERT_TRUE(qr_full_);
  controller_.Dismiss(); // sign-out, a reset, the link done
  EXPECT_FALSE(qr_full_);
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  Wait(std::chrono::seconds(2)); // past the tap guard
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  controller_.OnOpenQr();
  ASSERT_TRUE(qr_full_);
  controller_.ShowUnlock(); // a lock
  EXPECT_FALSE(qr_full_);
}

TEST_F(LinkPageTest, AReplyBeingLinkedIsNotInterruptedByTheExpiry) {
  controller_.OnLinkNext();
  ASSERT_TRUE(scan_done_);
  scan_done_("pp-browser-link-reply:AQ"); // scanned: the link is completing
  ASSERT_TRUE(link_);
  Wait(kWindow + std::chrono::minutes(1));
  controller_.Tick();
  EXPECT_FALSE(shown_.link_expired);
  EXPECT_EQ(scan_closes_, 0);
  // The link fails: the page is as before and a code that is due is shown as expired.
  controller_.ShowError("That is not a code from your main device.");
  controller_.Tick();
  EXPECT_TRUE(shown_.link_expired);
}

TEST_F(LinkPageTest, AThirtySecondCameraWithoutACodeOffersTheWayBackOnce) {
  controller_.OnLinkNext();
  ASSERT_TRUE(scan_done_);
  Wait(std::chrono::seconds(29));
  controller_.Tick();
  EXPECT_EQ(late_hints_, 0);
  Wait(std::chrono::seconds(1));
  controller_.Tick();
  EXPECT_EQ(late_hints_, 1);
  EXPECT_EQ(late_hint_, "Don't see a code? Go back and let your main device scan yours first.");
  EXPECT_EQ(late_hint_label_, "Back");
  controller_.Tick();
  EXPECT_EQ(late_hints_, 1) << "once";
  late_hint_action_(); // "Back"
  EXPECT_EQ(scan_closes_, 1);
  EXPECT_TRUE(shown_.active);
  EXPECT_FALSE(shown_.link_screen2) << "the first screen again, the code unchanged";
  EXPECT_FALSE(std::string(shown_.link_offer_qr.c_str()).empty());
}

TEST_F(LinkPageTest, TheHelperLineOpensWithCantScanUseText) {
  EXPECT_FALSE(shown_.link_text_open);
  controller_.OnLinkToggleText();
  EXPECT_TRUE(shown_.link_text_open);
  controller_.OnLinkToggleText();
  EXPECT_TRUE(shown_.link_text_open) << "a second tap keeps the helper line up";
}

TEST_F(LinkPageTest, ADeclinedSubmitLetsTheCodeExpireAgain) {
  controller_.OnLinkNext();
  ASSERT_TRUE(scan_done_);
  scan_done_("pp-browser-link-reply:AQ"); // scanned: the link is completing
  ASSERT_TRUE(link_);
  Wait(kWindow + std::chrono::minutes(1));
  controller_.Tick();
  ASSERT_FALSE(shown_.link_expired) << "a link being completed is not interrupted";
  controller_.OnSubmitDeclined(); // the gate did not start it (another unlock was running)
  controller_.Tick();
  EXPECT_TRUE(shown_.link_expired);
}

TEST_F(LinkPageTest, TheCoresOfferGoingAwayExpiresThePageBeforeItsOwnFifteenMinutes) {
  bool alive = true;
  UnlockGateCompletePorts complete;
  complete.begin_link_offer = []() -> Roe<LinkOfferDisplay> {
    return LinkOfferDisplay{.qr_svg = "<rect/>", .text = "t", .code = "0427"};
  };
  complete.link_offer_alive = [&alive]() { return alive; };
  controller_.BindGateComplete(std::move(complete));
  controller_.Dismiss(); // out and in again with the new ports
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  Wait(std::chrono::seconds(2));
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  Wait(std::chrono::minutes(1));
  controller_.Tick();
  EXPECT_FALSE(shown_.link_expired);
  alive = false; // the core's own clock ran out (it counts the sleep this page's clock missed)
  controller_.Tick();
  EXPECT_TRUE(shown_.link_expired);
}

TEST_F(LinkPageTest, ThePageCountsTheFifteenMinutesOnTheLinkClockNotTheSteadyOne) {
  int64_t mono_ms = 1000;
  controller_.SetLinkClockForTest([&mono_ms]() { return mono_ms; });
  controller_.Dismiss();
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  Wait(std::chrono::seconds(2));
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  Wait(kWindow * 2); // the steady clock runs on; the link clock (the core's) did not move
  controller_.Tick();
  EXPECT_FALSE(shown_.link_expired);
  mono_ms += 15 * 60 * 1000;
  controller_.Tick();
  EXPECT_TRUE(shown_.link_expired);
}

TEST_F(LinkPageTest, TheFourDigitsAreOnTheLineUnderTheViewfinderUntilTheCameraIsDone) {
  controller_.OnLinkNext(); // the camera opens at once
  ASSERT_TRUE(scan_done_);
  ASSERT_FALSE(scan_digits_.empty());
  EXPECT_EQ(scan_digits_.back(), "Check these 4 digits on your main device: 0427");
  scan_done_("pp-browser-link-reply:AQ");
  EXPECT_TRUE(scan_digits_.back().empty());
  EXPECT_EQ(std::string(shown_.link_offer_code.c_str()), "0427") << "screen 2 keeps them while the link completes";
  EXPECT_TRUE(shown_.link_screen2);
}

TEST_F(LinkPageTest, TheDigitsLineGoesWhenTheCameraIsClosedOrTheCodeExpires) {
  controller_.OnLinkNext();
  ASSERT_TRUE(scan_closed_);
  scan_closed_(); // refused / cancelled
  EXPECT_TRUE(scan_digits_.back().empty());
  controller_.OnScanReply();
  EXPECT_FALSE(scan_digits_.back().empty());
  Wait(kWindow);
  controller_.Tick();
  EXPECT_TRUE(scan_digits_.back().empty());
}

TEST_F(LinkPageTest, AFullScreenCodeThatCouldNotOpenLeavesTheGateAsItWas) {
  qr_full_can_open_ = false;
  controller_.OnOpenQr();
  EXPECT_EQ(qr_full_opens_, 1);
  EXPECT_TRUE(shown_.active) << "no layer: the gate does not step aside";
  qr_full_can_open_ = true;
  controller_.OnOpenQr();
  EXPECT_EQ(qr_full_opens_, 2) << "the flag was rolled back, so the next tap tries again";
  EXPECT_TRUE(qr_full_);
  EXPECT_FALSE(shown_.active);
}

TEST_F(LinkPageTest, AFullScreenCodeClosedBySomeoneElseBringsTheGateBack) {
  controller_.OnOpenQr();
  ASSERT_TRUE(qr_full_);
  EXPECT_FALSE(shown_.active);
  qr_full_closed_(); // a call came up, or the window turned: the layer tells its opener
  EXPECT_TRUE(shown_.active);
  controller_.OnOpenQr();
  EXPECT_TRUE(qr_full_) << "and it can be opened again";
}

TEST_F(PinGateControllerTest, ThePhrasePageMakesNoOffer) {
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityPhrase();
  EXPECT_EQ(offers_, 0);
  EXPECT_TRUE(std::string(shown_.link_offer_qr.c_str()).empty());
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  EXPECT_EQ(forgotten_, 0);
}

TEST_F(PinGateControllerTest, AnOverLongTransferCodeSubmitsFromTheHiddenFullValue) {
  // B166/B167: the reply is a 1.6 KB blob kept out of the rendered link_payload (it froze the app). Submit
  // must still send the real value, which lives in link_payload_full while payload_hidden.
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  controller_.OnIdentityLink();
  ASSERT_TRUE(shown_.link_paste_mode);
  // The box renders nothing (the big code was hidden), but the full value is carried alongside.
  typed_payload_ = "";
  payload_hidden_ = true;
  hidden_full_ = "pp-browser-link-reply:" + std::string(1700, 'A');
  controller_.OnSubmit();
  ASSERT_TRUE(link_) << "the hidden full value is what gets sent";
  EXPECT_EQ(std::get<1>(*link_), hidden_full_);
}

// --- The number pad (DEV/PLAN-pin-gate-redesign.md B): the create state table, row by row ---

TEST_F(PinGateControllerTest, CreateKeypadDotsGrowWithInput) {
  ShowCreate();
  ASSERT_TRUE(shown_.keypad) << "a new PIN on a phone: the pad";
  EXPECT_EQ(shown_.keypad_slots, 0);
  EXPECT_EQ(Message(), Tr("pin.create_digits_message"));
  Keys("123");
  EXPECT_EQ(Pin(), "123");
  EXPECT_EQ(shown_.keypad_slots, 3);
  EXPECT_EQ(shown_.keypad_filled, 3);
  EXPECT_EQ(completes_, 0) << "a new PIN never submits by itself on its first entry";
}

TEST_F(PinGateControllerTest, CreateKeypadStopsAtEight) {
  ShowCreate();
  Keys("123456789");
  EXPECT_EQ(Pin(), "12345678");
  EXPECT_EQ(shown_.keypad_slots, 8);
}

TEST_F(PinGateControllerTest, CreateKeypadOkNeedsFour) {
  ShowCreate();
  Keys("123");
  EXPECT_FALSE(shown_.keypad_ok_shown);
  controller_.OnKeypadOk();
  EXPECT_EQ(Message(), Tr("pin.create_digits_message")) << "still the first entry";
  EXPECT_EQ(Pin(), "123");
  controller_.OnKey(4);
  EXPECT_TRUE(shown_.keypad_ok_shown);
}

TEST_F(PinGateControllerTest, CreateKeypadOkGoesToRepeat) {
  ShowCreate();
  Keys("12345");
  controller_.OnKeypadOk();
  EXPECT_EQ(shown_.keypad_slots, 5) << "as many dots as the first entry";
  EXPECT_EQ(shown_.keypad_filled, 0);
  EXPECT_EQ(Confirm(), "");
  EXPECT_FALSE(shown_.keypad_ok_shown);
  EXPECT_EQ(Message(), Tr("pin.create_repeat_message"));
}

TEST_F(PinGateControllerTest, CreateKeypadRepeatFills) {
  ShowCreate();
  Keys("12345");
  controller_.OnKeypadOk();
  Keys("12");
  EXPECT_EQ(Confirm(), "12");
  EXPECT_EQ(shown_.keypad_filled, 2);
  EXPECT_EQ(shown_.keypad_slots, 5);
  EXPECT_EQ(Pin(), "12345") << "the first entry stays";
}

TEST_F(PinGateControllerTest, CreateKeypadRepeatMatchCompletes) {
  ShowCreate();
  Keys("12345");
  controller_.OnKeypadOk();
  Keys("12345");
  EXPECT_EQ(completes_, 1) << "the full repeat submits by itself";
  EXPECT_EQ(typed_pin_, "12345");
  EXPECT_TRUE(typed_create_);
  EXPECT_TRUE(shown_.keypad_busy) << "until the vault answers";
  controller_.OnKey(1);
  EXPECT_EQ(completes_, 1);
}

TEST_F(PinGateControllerTest, CreateKeypadRepeatMismatchRestarts) {
  ShowCreate();
  Keys("12345");
  controller_.OnKeypadOk();
  Keys("12346");
  EXPECT_EQ(completes_, 0);
  EXPECT_EQ(ErrorText(), Tr("pin.error.mismatch"));
  EXPECT_EQ(Pin(), "");
  EXPECT_EQ(Confirm(), "");
  EXPECT_EQ(shown_.keypad_slots, 0) << "back to the first entry";
  EXPECT_EQ(Message(), Tr("pin.create_digits_message"));
  Keys("2468");
  EXPECT_EQ(Pin(), "2468") << "the first entry again, not the repeat";
}

TEST_F(PinGateControllerTest, CreateKeypadBackspace) {
  ShowCreate();
  Keys("1234");
  controller_.OnBackspace();
  EXPECT_EQ(Pin(), "123");
  EXPECT_EQ(shown_.keypad_slots, 3);
  controller_.OnKey(4);
  controller_.OnKeypadOk();
  controller_.OnKey(1);
  controller_.OnBackspace();
  EXPECT_EQ(Confirm(), "");
  controller_.OnBackspace(); // an empty repeat does not go back to the first entry
  EXPECT_EQ(Confirm(), "");
  EXPECT_EQ(Pin(), "1234");
  EXPECT_EQ(Message(), Tr("pin.create_repeat_message"));
}

TEST_F(PinGateControllerTest, CreateKeypadSwitchToText) {
  ShowCreate();
  Keys("1234");
  const int remounts = remounts_;
  EXPECT_EQ(std::string(shown_.keypad_text_label.c_str()), Tr("pin.create_use_text"));
  controller_.OnUseText();
  EXPECT_FALSE(shown_.keypad);
  EXPECT_TRUE(shown_.ask_confirm) << "the field and its confirmation";
  EXPECT_EQ(Pin(), "");
  EXPECT_GT(remounts_, remounts) << "the field instead of the pad";
  field_pin_ = "correct horse";
  field_confirm_ = "correct horse";
  controller_.OnSubmit();
  EXPECT_EQ(typed_pin_, "correct horse");
  EXPECT_TRUE(typed_create_);
}

TEST_F(PinGateControllerTest, CreateTextSwitchToKeypad) {
  ShowCreate();
  controller_.OnUseText();
  ASSERT_FALSE(shown_.keypad);
  EXPECT_TRUE(shown_.keypad_offered);
  field_pin_ = "12";
  controller_.OnUseKeypad();
  field_pin_.reset();
  EXPECT_TRUE(shown_.keypad);
  EXPECT_EQ(Pin(), "");
  EXPECT_EQ(shown_.keypad_slots, 0);
  EXPECT_EQ(Message(), Tr("pin.create_digits_message"));
}

TEST_F(PinGateControllerTest, CreateTextChecksLengthAndRepeatAsBefore) {
  keypad_available_ = false; // desktop: the field, as before
  ShowCreate();
  EXPECT_FALSE(shown_.keypad);
  EXPECT_FALSE(shown_.keypad_offered);
  field_pin_ = "123";
  field_confirm_ = "123";
  controller_.OnSubmit();
  EXPECT_EQ(ErrorText(), Tr("errors.pin.too_short"));
  field_pin_ = "1234";
  field_confirm_ = "1243";
  controller_.OnSubmit();
  EXPECT_EQ(ErrorText(), Tr("pin.error.mismatch"));
  EXPECT_EQ(completes_, 0);
}

// --- Unlock on the pad ---

TEST_F(PinGateControllerTest, UnlockKeypadAutoSubmitsAtLength) {
  pin_digits_ = 6;
  controller_.ShowUnlock();
  ASSERT_TRUE(shown_.keypad);
  EXPECT_EQ(shown_.keypad_slots, 6);
  Keys("13579");
  EXPECT_EQ(completes_, 0);
  EXPECT_EQ(shown_.keypad_filled, 5);
  controller_.OnKey(1);
  EXPECT_EQ(completes_, 1);
  EXPECT_EQ(typed_pin_, "135791");
  EXPECT_FALSE(typed_create_);
}

TEST_F(PinGateControllerTest, UnlockKeypadIgnoresKeysWhileVerifying) {
  pin_digits_ = 4;
  controller_.ShowUnlock();
  Keys("1234");
  ASSERT_TRUE(shown_.keypad_busy);
  const PinGateState before = shown_;
  controller_.OnKey(5);
  controller_.OnBackspace();
  controller_.OnUseText();
  controller_.OnSubmit();
  EXPECT_EQ(Pin(), std::string(before.pin.c_str()));
  EXPECT_TRUE(shown_.keypad);
  EXPECT_TRUE(shown_.keypad_busy);
  EXPECT_EQ(completes_, 1) << "one check only";
}

TEST_F(PinGateControllerTest, UnlockKeypadWrongPinClears) {
  pin_digits_ = 4;
  controller_.ShowUnlock();
  Keys("1234");
  controller_.ShowError(Tr("pin.error.wrong")); // what the unlock gate reports
  EXPECT_FALSE(shown_.keypad_busy);
  EXPECT_EQ(Pin(), "");
  EXPECT_EQ(shown_.keypad_filled, 0);
  EXPECT_EQ(ErrorText(), Tr("pin.error.wrong"));
  Keys("4321");
  EXPECT_EQ(completes_, 2) << "and the next try goes in";
}

TEST_F(PinGateControllerTest, UnlockKeypadNotOnDesktop) {
  keypad_available_ = false;
  pin_digits_ = 6;
  controller_.ShowUnlock();
  EXPECT_FALSE(shown_.keypad);
  EXPECT_FALSE(shown_.keypad_offered);
  controller_.OnKey(1);
  EXPECT_EQ(Pin(), "");
  field_pin_ = "135790";
  controller_.OnSubmit();
  EXPECT_EQ(typed_pin_, "135790");
}

TEST_F(PinGateControllerTest, UnlockKeypadBackspace) {
  pin_digits_ = 4;
  controller_.ShowUnlock();
  Keys("12");
  controller_.OnBackspace();
  EXPECT_EQ(Pin(), "1");
  EXPECT_EQ(shown_.keypad_filled, 1);
  controller_.OnBackspace();
  controller_.OnBackspace();
  EXPECT_EQ(Pin(), "");
  Keys("1234");
  EXPECT_EQ(typed_pin_, "1234");
}

TEST_F(PinGateControllerTest, UnlockKeypadSwitchToTextAcceptsAnyPin) {
  pin_digits_ = 4;
  controller_.ShowUnlock();
  EXPECT_EQ(std::string(shown_.keypad_text_label.c_str()), Tr("pin.keypad_use_text"));
  Keys("12");
  controller_.OnUseText();
  EXPECT_FALSE(shown_.keypad);
  EXPECT_FALSE(shown_.ask_confirm);
  EXPECT_EQ(Pin(), "");
  field_pin_ = "1234567890"; // remembered as four digits, typed as ten: still goes in
  controller_.OnSubmit();
  EXPECT_EQ(typed_pin_, "1234567890");
}

TEST_F(PinGateControllerTest, UnlockTextSwitchToKeypadWhenDigitsKnown) {
  controller_.ShowUnlock(); // unknown kind (a profile from before): the field
  EXPECT_FALSE(shown_.keypad);
  EXPECT_FALSE(shown_.keypad_offered);
  controller_.OnUseKeypad();
  EXPECT_FALSE(shown_.keypad);

  pin_digits_ = 0; // a text PIN
  controller_.ShowUnlock();
  EXPECT_FALSE(shown_.keypad);
  EXPECT_FALSE(shown_.keypad_offered);

  pin_digits_ = 5;
  controller_.ShowUnlock();
  ASSERT_TRUE(shown_.keypad);
  controller_.OnUseText();
  EXPECT_TRUE(shown_.keypad_offered);
  controller_.OnUseKeypad();
  EXPECT_TRUE(shown_.keypad);
  EXPECT_EQ(shown_.keypad_slots, 5);
}

// --- B2: settings asks on the gate ---

TEST_F(PinGateControllerTest, VerifyKeypadAutoSubmitsAndCallsBack) {
  pin_digits_ = 4;
  controller_.ShowVerify(PinVerifyPurpose::LinkDevice, Check(), [this]() { ++verified_ok_; });
  ASSERT_TRUE(shown_.verify_mode);
  ASSERT_TRUE(shown_.keypad);
  EXPECT_EQ(Message(), Tr("pin.verify_export_message"));
  Keys("2468");
  ASSERT_EQ(checked_, std::vector<std::string>{"2468"});
  EXPECT_TRUE(shown_.keypad_busy);
  EXPECT_EQ(verified_ok_, 0) << "not before the check passed";
  EXPECT_EQ(completes_, 0) << "never the unlock gate";
  check_done_(Roe<void>{});
  EXPECT_FALSE(shown_.active) << "the gate closed";
  EXPECT_EQ(verified_ok_, 1);
}

TEST_F(PinGateControllerTest, VerifyWrongPinStays) {
  pin_digits_ = 4;
  controller_.ShowVerify(PinVerifyPurpose::ShowRecoveryPhrase, Check(), [this]() { ++verified_ok_; });
  EXPECT_EQ(Message(), Tr("pin.verify_recovery_message"));
  Keys("1111");
  check_done_(WrongPin());
  EXPECT_TRUE(shown_.active);
  EXPECT_TRUE(shown_.verify_mode);
  EXPECT_EQ(ErrorText(), Tr("pin.error.wrong"));
  EXPECT_EQ(Pin(), "");
  EXPECT_FALSE(shown_.keypad_busy);
  EXPECT_EQ(verified_ok_, 0);
  Keys("2468");
  EXPECT_EQ(checked_.size(), 2U) << "another try";
}

TEST_F(PinGateControllerTest, VerifyCancelReturns) {
  pin_digits_ = 4;
  controller_.ShowVerify(PinVerifyPurpose::LinkDevice, Check(), [this]() { ++verified_ok_; });
  Keys("2468");
  controller_.OnCancel(); // while the check runs
  EXPECT_FALSE(shown_.active) << "back to settings";
  check_done_(Roe<void>{});
  EXPECT_EQ(verified_ok_, 0) << "a late answer does nothing";
  EXPECT_FALSE(shown_.active);
}

TEST_F(PinGateControllerTest, ChangeKeypadThreeSteps) {
  pin_digits_ = 4;
  controller_.ShowChange(Check(), Change());
  ASSERT_TRUE(shown_.change_mode);
  ASSERT_TRUE(shown_.keypad);
  EXPECT_EQ(shown_.keypad_slots, 4) << "the current PIN's length is known";
  EXPECT_EQ(Message(), Tr("pin.change_old_message"));
  Keys("1234");
  ASSERT_EQ(checked_, std::vector<std::string>{"1234"});
  check_done_(Roe<void>{});
  // Step 2: a new PIN, as on create.
  EXPECT_TRUE(shown_.active);
  EXPECT_TRUE(shown_.keypad);
  EXPECT_EQ(shown_.keypad_slots, 0);
  EXPECT_EQ(Message(), Tr("pin.create_digits_message"));
  EXPECT_EQ(std::string(shown_.keypad_text_label.c_str()), Tr("pin.create_use_text"));
  Keys("135790");
  controller_.OnKeypadOk();
  // Step 3: again.
  EXPECT_EQ(Message(), Tr("pin.create_repeat_message"));
  EXPECT_EQ(shown_.keypad_slots, 6);
  Keys("135790");
  ASSERT_EQ(changes_, (std::vector<std::pair<std::string, std::string>>{{"1234", "135790"}}));
  EXPECT_TRUE(shown_.active) << "until the change is done";
  change_done_(Roe<void>{});
  EXPECT_FALSE(shown_.active);
  EXPECT_EQ(completes_, 0) << "never the unlock gate";
}

TEST_F(PinGateControllerTest, ChangeOldPinWrongStays) {
  pin_digits_ = 4;
  controller_.ShowChange(Check(), Change());
  Keys("9999");
  check_done_(WrongPin());
  EXPECT_EQ(ErrorText(), Tr("pin.error.wrong"));
  EXPECT_EQ(Message(), Tr("pin.change_old_message")) << "still the first step";
  EXPECT_EQ(shown_.keypad_slots, 4);
  EXPECT_EQ(Pin(), "");
  EXPECT_TRUE(changes_.empty());
}

TEST_F(PinGateControllerTest, ChangeRepeatMismatchBackToNew) {
  pin_digits_ = 4;
  controller_.ShowChange(Check(), Change());
  Keys("1234");
  check_done_(Roe<void>{});
  Keys("5678");
  controller_.OnKeypadOk();
  Keys("5679");
  EXPECT_TRUE(changes_.empty());
  EXPECT_EQ(ErrorText(), Tr("pin.error.mismatch"));
  EXPECT_EQ(Message(), Tr("pin.create_digits_message")) << "the new PIN again, not the current one";
  EXPECT_EQ(Pin(), "");
  Keys("2468");
  controller_.OnKeypadOk();
  Keys("2468");
  ASSERT_EQ(changes_, (std::vector<std::pair<std::string, std::string>>{{"1234", "2468"}}));
}

TEST_F(PinGateControllerTest, ChangeTextModeWhenUnknown) {
  controller_.ShowChange(Check(), Change()); // the current PIN's kind unknown: the field
  EXPECT_FALSE(shown_.keypad);
  EXPECT_FALSE(shown_.ask_confirm);
  field_pin_ = "old secret";
  controller_.OnSubmit();
  ASSERT_EQ(checked_, std::vector<std::string>{"old secret"});
  field_pin_.reset();
  check_done_(Roe<void>{});
  // The new PIN: the pad on a phone (digits by default), with the field one tap away.
  EXPECT_TRUE(shown_.keypad);
  controller_.OnUseText();
  EXPECT_TRUE(shown_.ask_confirm);
  EXPECT_EQ(Message(), Tr("pin.change_new_message"));
  field_pin_ = "new secret";
  field_confirm_ = "new secret";
  controller_.OnSubmit();
  ASSERT_EQ(changes_, (std::vector<std::pair<std::string, std::string>>{{"old secret", "new secret"}}));
}

// The gate declined a full pad's PIN (another unlock was running) and said so: the pad takes keys again.
TEST_F(PinGateControllerTest, ADeclinedPinLeavesThePadUsable) {
  pin_digits_ = 4;
  controller_.ShowUnlock();
  Keys("1234");
  ASSERT_TRUE(shown_.keypad_busy);
  ASSERT_EQ(completes_, 1);

  controller_.OnSubmitDeclined();
  EXPECT_FALSE(shown_.keypad_busy);
  EXPECT_EQ(Pin(), "");
  EXPECT_EQ(shown_.keypad_filled, 0);
  Keys("1234");
  EXPECT_EQ(completes_, 2) << "typed and submitted again";
}

// Kenneth 2026-11-07: on the app default PIN, Change PIN starts at the new PIN; the change gets the default PIN.
TEST_F(PinGateControllerTest, ChangeFromTheDefaultPinStartsAtTheNewPin) {
  pin_digits_.reset();
  controller_.ShowChange(Check(), Change(), SecretText(std::string(kDefaultProfilePin)));
  ASSERT_TRUE(shown_.change_mode);
  EXPECT_TRUE(shown_.keypad) << "a new PIN: the pad on a phone";
  EXPECT_EQ(Message(), Tr("pin.create_digits_message"));
  Keys("2468");
  controller_.OnKeypadOk();
  Keys("2468");
  EXPECT_TRUE(checked_.empty()) << "no current PIN asked or checked";
  ASSERT_EQ(changes_, (std::vector<std::pair<std::string, std::string>>{{std::string(kDefaultProfilePin), "2468"}}));
  change_done_(Roe<void>{});
  EXPECT_FALSE(shown_.active);
}

// Removing the PIN asks for the current one with the plain "remove it" wording, in both languages.
TEST_F(PinGateControllerTest, RemovingThePinAsksForTheCurrentPinInPlainWords) {
  for (const char* language : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(language);
    controller_.ShowVerify(PinVerifyPurpose::RemovePin, Check(), [] {});
    EXPECT_EQ(Message(), Tr("pin.verify_remove_message")) << language;
  }
  LocalizationService::Instance().SetPreferredLanguage("en");
  controller_.ShowVerify(PinVerifyPurpose::RemovePin, Check(), [] {});
  EXPECT_EQ(Message(), "Enter your current PIN to remove it");
  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  controller_.ShowVerify(PinVerifyPurpose::RemovePin, Check(), [] {});
  EXPECT_EQ(Message(), "输入当前 PIN 码，取消它");
  LocalizationService::Instance().SetPreferredLanguage("en");
}

// Face / fingerprint unlock (at-rest A014, DEV/PLAN-pin-gate-redesign.md C): the unlock door's key (pad) / link
// (field) prompts again; only there, and not while a PIN is being checked.
TEST_F(PinGateControllerTest, UnlockShowsTheBiometricKeyWhenOn) {
  pin_digits_ = 6;
  biometric_kind_ = "face";
  controller_.ShowUnlock();
  EXPECT_TRUE(shown_.biometric_first) << "the door opens with the key and Enter PIN only";
  EXPECT_TRUE(shown_.biometric_key);
  EXPECT_EQ(std::string(shown_.biometric_kind.c_str()), "face");
  EXPECT_EQ(std::string(shown_.message.c_str()), Tr("pin.biometric_first.face"));
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 1);
  const int remounts = remounts_;
  controller_.OnUsePin();
  EXPECT_FALSE(shown_.biometric_first);
  EXPECT_GT(remounts_, remounts) << "the pad instead of the key-only door";
  EXPECT_EQ(std::string(shown_.message.c_str()), Tr("pin.unlock_message"));
  EXPECT_TRUE(shown_.keypad);
  EXPECT_TRUE(shown_.biometric_key);
  EXPECT_FALSE(shown_.keypad_ok_shown) << "the bottom-left key is free for it";
  controller_.OnUsePin();
  EXPECT_EQ(remounts_, remounts + 1) << "nothing more to open";

  controller_.OnUseText(); // the field: the link prompts too
  EXPECT_FALSE(shown_.keypad);
  EXPECT_TRUE(shown_.biometric_key);
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 2);

  biometric_kind_.clear(); // off
  controller_.ShowUnlock();
  EXPECT_FALSE(shown_.biometric_key);
  EXPECT_FALSE(shown_.biometric_first) << "straight to the pad";
  EXPECT_EQ(std::string(shown_.message.c_str()), Tr("pin.unlock_message"));
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 2);
}

TEST_F(PinGateControllerTest, AKeyOnlyDoorTakesNoPadOrFieldEvents) {
  pin_digits_ = 4;
  biometric_kind_ = "face";
  controller_.ShowUnlock();
  ASSERT_TRUE(shown_.biometric_first);
  const int completes = completes_;
  Keys("1234");
  EXPECT_EQ(completes_, completes) << "no pad to type on";
  EXPECT_FALSE(shown_.keypad_busy);
  controller_.OnUseText();
  EXPECT_TRUE(shown_.keypad) << "the mode cannot flip behind the key-only door";
  controller_.OnSubmit();
  EXPECT_EQ(completes_, completes);
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 1) << "the key itself still prompts";
}

TEST_F(PinGateControllerTest, ALostBiometricUnlockKeepsTheWaitingScreensWords) {
  pin_digits_ = 4;
  biometric_kind_ = "face";
  controller_.ShowUnlock();
  controller_.SetWaitingDeviceUnlock(true);
  controller_.ShowBiometricReset("turn it on again");
  EXPECT_EQ(std::string(shown_.message.c_str()), Tr("pin.unlock_phone_call_message"));
  EXPECT_FALSE(shown_.biometric_first);
}

TEST_F(PinGateControllerTest, TheBiometricKeyIsOnlyOnTheUnlockDoor) {
  pin_digits_ = 4;
  biometric_kind_ = "touch";
  controller_.ShowVerify(PinVerifyPurpose::EnableBiometric, Check(), [] {});
  EXPECT_FALSE(shown_.biometric_key);
  EXPECT_FALSE(shown_.biometric_first);
  controller_.ShowChange(Check(), Change());
  EXPECT_FALSE(shown_.biometric_key);
  ShowCreate();
  EXPECT_FALSE(shown_.biometric_key);
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 0);
}

TEST_F(PinGateControllerTest, TheBiometricKeyWaitsWhileThePinIsChecked) {
  pin_digits_ = 4;
  biometric_kind_ = "face";
  controller_.ShowUnlock();
  controller_.OnUsePin();
  Keys("1234");
  ASSERT_TRUE(shown_.keypad_busy);
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 0);
}

TEST_F(PinGateControllerTest, ALostBiometricUnlockHidesTheKeyAndSaysWhy) {
  pin_digits_ = 4;
  biometric_kind_ = "face";
  controller_.ShowUnlock();
  controller_.OnUsePin();
  Keys("12");
  controller_.ShowBiometricReset("turn it on again");
  EXPECT_FALSE(shown_.biometric_key);
  EXPECT_FALSE(shown_.biometric_first);
  EXPECT_EQ(std::string(shown_.biometric_hint.c_str()), "turn it on again");
  EXPECT_EQ(Pin(), "12") << "what was typed stays";
  controller_.OnBiometric();
  EXPECT_EQ(biometric_tries_, 0);
}

// Lost while the door is still key-only: the pad opens by itself (there is no key left to tap).
TEST_F(PinGateControllerTest, ALostBiometricUnlockOpensThePadOnAKeyOnlyDoor) {
  pin_digits_ = 4;
  biometric_kind_ = "face";
  controller_.ShowUnlock();
  ASSERT_TRUE(shown_.biometric_first);
  const int remounts = remounts_;
  controller_.ShowBiometricReset("turn it on again");
  EXPECT_FALSE(shown_.biometric_first);
  EXPECT_FALSE(shown_.biometric_key);
  EXPECT_TRUE(shown_.keypad);
  EXPECT_GT(remounts_, remounts);
  EXPECT_EQ(std::string(shown_.message.c_str()), Tr("pin.unlock_message"));
  EXPECT_EQ(std::string(shown_.biometric_hint.c_str()), "turn it on again");
}

// The reset's confirm tap, or the fork's own button, delivered twice (a trackpad's touch and the mouse click made from
// it): the second copy, landing on the page that just appeared, picks nothing there; a real tap after the guard does.
TEST_F(PinGateControllerTest, AChoicePageIgnoresTheTapThatBroughtItUp) {
  controller_.SetClockForTest([this]() { return clock_; });
  controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
  clock_ += std::chrono::milliseconds(200);
  controller_.OnIdentityLink();
  controller_.OnIdentityPhrase();
  controller_.OnIdentityBack();
  EXPECT_TRUE(shown_.identity_fork_mode) << "still the fork: nothing is picked by the tap that brought the page";
  EXPECT_EQ(default_pin_completes_, 0);
  clock_ += PinGateController::kChoiceTapGuard;
  controller_.OnIdentityLink();
  EXPECT_FALSE(shown_.chooser_mode) << "no PIN question on the link path";
  EXPECT_TRUE(shown_.link_paste_mode) << "a real tap goes straight to the link page";
}

// DEV/DESIGN-register-later.md § 1: the gate asks for the fork on a profile with nothing of an account (a fresh
// install, a reset): no page, the gate's own default-PIN completion once.
TEST_F(PinGateControllerTest, AnEmptyProfileGetsNoForkAndCompletesWithTheDefaultPin) {
  controller_.OnIdentityForkRequested(/*restore_requested=*/false, /*profile_has_account_files=*/false);
  EXPECT_EQ(default_pin_completes_, 1);
  EXPECT_FALSE(shown_.active) << "no page at all";
  EXPECT_FALSE(shown_.identity_fork_mode);
  EXPECT_EQ(completes_, 0) << "no typed PIN";
}

// "I already have an account" asked for it: the recovery phrase, linking and Back; no "New account".
TEST_F(PinGateControllerTest, ARestoreRequestShowsTheForkWithoutNewAccount) {
  controller_.OnIdentityForkRequested(/*restore_requested=*/true, /*profile_has_account_files=*/false);
  ASSERT_TRUE(shown_.active);
  EXPECT_TRUE(shown_.identity_fork_mode);
  EXPECT_TRUE(shown_.fork_restore_only);
  EXPECT_FALSE(shown_.fork_leftover);
  controller_.OnIdentityNew();
  EXPECT_EQ(default_pin_completes_, 0) << "no New account on this fork";
  EXPECT_TRUE(shown_.identity_fork_mode);
  controller_.OnIdentityPhrase();
  EXPECT_FALSE(shown_.chooser_mode);
  EXPECT_TRUE(shown_.link_paste_mode) << "the phrase page, straight";
  EXPECT_TRUE(shown_.phrase_flow);
}

// Back on the restore-only fork, and its Escape / system back: the restore request is dropped and the app opens with a
// new, empty profile (the same silent completion).
TEST_F(PinGateControllerTest, BackOnTheRestoreForkDropsTheRequestAndOpensTheApp) {
  int cancelled = 0;
  UnlockGateCompletePorts complete;
  complete.complete_with_default_pin = [this]() { ++default_pin_completes_; };
  complete.cancel_restore = [&]() { ++cancelled; };
  complete.cancel = [this]() { ++gate_cancels_; };
  controller_.BindGateComplete(std::move(complete));
  for (const bool key : {false, true}) {
    controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
    if (key) {
      controller_.OnCancel();
    } else {
      controller_.OnIdentityBack();
    }
    EXPECT_FALSE(shown_.active) << "key=" << key;
  }
  EXPECT_EQ(cancelled, 2);
  EXPECT_EQ(default_pin_completes_, 2);
  EXPECT_EQ(gate_cancels_, 0) << "not the gate's Cancel: that would bring the fork back";
}

// Old data that cannot be opened (account files, no vault): the fork with its note; each choice asks first, then the
// profile is reset in the app, then the choice goes on. Cancel on the question clears nothing.
TEST_F(PinGateControllerTest, OldDataWithoutAVaultAsksThenResetsBeforeEachChoice) {
  int resets = 0;
  int new_after_reset = 0;
  UnlockGateCompletePorts complete;
  complete.complete_with_default_pin = [this]() { ++default_pin_completes_; };
  complete.reset_leftover = [&]() -> Roe<void> {
    ++resets;
    return {};
  };
  complete.on_leftover_new_account = [&]() { ++new_after_reset; };
  complete.cancel = [this]() { ++gate_cancels_; };
  controller_.BindGateComplete(std::move(complete));

  controller_.OnIdentityForkRequested(/*restore_requested=*/false, /*profile_has_account_files=*/true);
  ASSERT_TRUE(shown_.identity_fork_mode);
  EXPECT_TRUE(shown_.fork_leftover);
  EXPECT_FALSE(shown_.fork_restore_only);
  EXPECT_EQ(Message(), Tr("pin.identity_fork_leftover_message"));

  controller_.OnIdentityNew();
  EXPECT_TRUE(shown_.fork_confirm) << "asked first";
  EXPECT_EQ(resets, 0);
  controller_.OnCancel();
  EXPECT_FALSE(shown_.fork_confirm) << "Cancel: back to the fork";
  EXPECT_TRUE(shown_.fork_leftover);
  EXPECT_EQ(resets, 0) << "nothing cleared";
  EXPECT_EQ(gate_cancels_, 0);

  controller_.OnIdentityNew();
  controller_.OnForkConfirm();
  EXPECT_EQ(resets, 1);
  EXPECT_EQ(new_after_reset, 1) << "the name page follows the new vault";
  EXPECT_EQ(default_pin_completes_, 1);
  EXPECT_FALSE(shown_.active);

  controller_.ShowIdentityFork(IdentityForkMode::Leftover);
  controller_.OnIdentityPhrase();
  controller_.OnForkConfirm();
  EXPECT_EQ(resets, 2);
  EXPECT_FALSE(shown_.chooser_mode);
  EXPECT_TRUE(shown_.link_paste_mode) << "then the phrase page";
  EXPECT_TRUE(shown_.phrase_flow);
  EXPECT_EQ(new_after_reset, 1);

  controller_.ShowIdentityFork(IdentityForkMode::Leftover);
  controller_.OnIdentityLink();
  controller_.OnForkConfirm();
  EXPECT_EQ(resets, 3);
  EXPECT_FALSE(shown_.chooser_mode);
  EXPECT_TRUE(shown_.link_paste_mode) << "then the link page";
  EXPECT_FALSE(shown_.phrase_flow);
}

// The reset over old data failed: the fork stays with the reason, nothing goes on.
TEST_F(PinGateControllerTest, AFailedResetOfOldDataKeepsTheForkWithItsReason) {
  UnlockGateCompletePorts complete;
  complete.complete_with_default_pin = [this]() { ++default_pin_completes_; };
  complete.reset_leftover = []() -> Roe<void> {
    return AppError::Storage(Err::Storage::Failed, "Failed to delete profile data: busy");
  };
  controller_.BindGateComplete(std::move(complete));
  controller_.ShowIdentityFork(IdentityForkMode::Leftover);
  controller_.OnIdentityNew();
  controller_.OnForkConfirm();
  EXPECT_TRUE(shown_.identity_fork_mode);
  EXPECT_TRUE(shown_.fork_leftover);
  EXPECT_FALSE(shown_.fork_confirm);
  EXPECT_FALSE(ErrorText().empty());
  EXPECT_EQ(default_pin_completes_, 0);
}

// The silent completion failed: no PIN page (there is no PIN to type), the app is told; Retry completes again; another
// error path (an unlock door's) still shows on its page.
TEST_F(PinGateControllerTest, AFailedSilentCompletionShowsNoPinPageAndRetries) {
  std::vector<std::string> failures;
  UnlockGateCompletePorts complete;
  complete.complete_with_default_pin = [this]() { ++default_pin_completes_; };
  complete.on_auto_complete_failed = [&](const std::string& message) { failures.push_back(message); };
  controller_.BindGateComplete(std::move(complete));
  EXPECT_FALSE(controller_.RetryAutoComplete()) << "nothing to retry";
  controller_.AutoCompleteWithDefaultPin();
  ASSERT_EQ(default_pin_completes_, 1);
  controller_.ShowError("disk full");
  EXPECT_FALSE(shown_.active) << "no unlock page";
  EXPECT_EQ(failures, std::vector<std::string>{"disk full"});
  EXPECT_TRUE(controller_.AutoCompleteFailed());
  EXPECT_TRUE(controller_.RetryAutoComplete());
  EXPECT_EQ(default_pin_completes_, 2);
  EXPECT_FALSE(controller_.RetryAutoComplete()) << "once per failure";
  controller_.Dismiss(); // it worked
  EXPECT_FALSE(controller_.AutoCompleteFailed());
  controller_.ShowError("Incorrect PIN");
  EXPECT_TRUE(shown_.active) << "an ordinary error opens the unlock door as before";
  EXPECT_EQ(failures.size(), 1u);
}

namespace {
std::filesystem::path UniqueDir(const std::string& stem) {
  return std::filesystem::temp_directory_path() /
         (stem + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
          std::to_string(reinterpret_cast<std::uintptr_t>(&stem)) + "_" + std::to_string(std::random_device{}()));
}
} // namespace

// The real unlock gate behind the wiring Application makes (show_identity_fork → OnIdentityForkRequested, the
// completion = the gate's CompleteWithDefaultPin): a fresh install's first frame opens the vault under the app's
// default PIN with pin_is_default recorded and no page; the gate is free afterwards (its `showing_` released by its own
// Finish): a later EnsureUnlocked still answers, and a later request for the fork is asked again.
TEST_F(PinGateControllerTest, AFreshInstallThroughTheRealGateOpensWithTheDefaultPinAndLeavesTheGateFree) {
  const auto dir = UniqueDir("pp_auto_default_pin");
  std::filesystem::create_directories(dir);
  ProfileSecretsEngine engine;
  ASSERT_TRUE(engine.Initialize(dir.string()));
  ProfileUnlockGate gate;
  gate.BindSecrets(engine);
  std::optional<bool> pin_is_default;
  bool ready = false;
  int forks = 0;
  int dismissed = 0;
  ProfileUnlockPorts ports;
  ports.messaging_initialized = []() { return true; };
  ports.messaging_ready = [&ready]() { return ready; };
  ports.ensure_messaging_ready = [&ready]() -> Roe<void> {
    ready = true;
    return {};
  };
  ports.pin_is_default = [&]() { return pin_is_default.value_or(false); };
  ports.set_pin_is_default = [&](const bool is_default) { pin_is_default = is_default; };
  ports.ui.show_identity_fork = [&]() {
    ++forks;
    controller_.OnIdentityForkRequested(/*restore_requested=*/false, /*profile_has_account_files=*/false);
  };
  ports.ui.show_unlock = [this]() { controller_.ShowUnlock(); };
  ports.ui.show_error = [this](const std::string& message) { controller_.ShowError(message); };
  ports.ui.dismiss = [&]() {
    ++dismissed;
    controller_.Dismiss();
  };
  gate.BindPorts(std::move(ports));
  UnlockGateCompletePorts complete;
  complete.complete_with_default_pin = [&gate]() { gate.CompleteWithDefaultPin(); };
  complete.cancel = [&gate]() { gate.Cancel(); };
  controller_.BindGateComplete(std::move(complete));

  ASSERT_FALSE(engine.HasVault());
  gate.BeginDeferredUnlockAfterFirstPresent();

  EXPECT_EQ(forks, 1);
  EXPECT_TRUE(engine.HasVault());
  EXPECT_TRUE(engine.IsUnlocked());
  ASSERT_TRUE(pin_is_default.has_value());
  EXPECT_TRUE(*pin_is_default) << "the same record as \"Just continue\"";
  EXPECT_FALSE(shown_.active) << "no page was ever shown";
  EXPECT_EQ(dismissed, 1);
  EXPECT_FALSE(gate.IsUnlockInProgress());

  std::optional<bool> later;
  gate.EnsureUnlocked([&later](const bool unlocked) { later = unlocked; });
  ASSERT_TRUE(later.has_value()) << "the gate answers: nothing is stuck behind a fork that never showed";
  EXPECT_TRUE(*later);

  // The vault really is sealed with the app's known PIN.
  EXPECT_TRUE(static_cast<bool>(engine.VerifyPin(kDefaultProfilePin)));

  // The app's reset (the directory wiped and made again, messaging not ready): the gate asks for the fork again and it
  // completes again the same way (a registered user's reset in Settings lands on the AI home).
  engine.Shutdown();
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  ASSERT_TRUE(engine.Initialize(dir.string()));
  ready = false;
  pin_is_default.reset();
  std::optional<bool> after_reset;
  gate.EnsureUnlocked([&after_reset](const bool unlocked) { after_reset = unlocked; });
  EXPECT_EQ(forks, 2);
  ASSERT_TRUE(after_reset.has_value());
  EXPECT_TRUE(*after_reset);
  EXPECT_TRUE(engine.HasVault());
  EXPECT_TRUE(pin_is_default.value_or(false));

  gate.BindPorts({});
  controller_.BindGateComplete({});
  engine.Shutdown();
  std::filesystem::remove_all(dir);
}

// The real gate, "I already have an account": with the request set, the reset's fork is the restore-only one; its Back
// drops the request and completes silently; the gate stays usable.
TEST_F(PinGateControllerTest, TheRestoreForkThroughTheRealGateGoesBackToTheApp) {
  const auto dir = UniqueDir("pp_restore_fork");
  std::filesystem::create_directories(dir);
  ProfileSecretsEngine engine;
  ASSERT_TRUE(engine.Initialize(dir.string()));
  ProfileUnlockGate gate;
  gate.BindSecrets(engine);
  bool restore_requested = true;
  bool ready = false;
  ProfileUnlockPorts ports;
  ports.messaging_initialized = []() { return true; };
  ports.messaging_ready = [&ready]() { return ready; };
  ports.ensure_messaging_ready = [&ready]() -> Roe<void> {
    ready = true;
    return {};
  };
  ports.set_pin_is_default = [](bool) {};
  ports.ui.show_identity_fork = [&]() {
    controller_.OnIdentityForkRequested(restore_requested, /*profile_has_account_files=*/false);
  };
  ports.ui.show_chooser = [this]() { controller_.ShowChooser(); };
  ports.ui.dismiss = [this]() { controller_.Dismiss(); };
  gate.BindPorts(std::move(ports));
  UnlockGateCompletePorts complete;
  complete.complete_with_default_pin = [&gate]() { gate.CompleteWithDefaultPin(); };
  complete.cancel = [&gate]() { gate.Cancel(); };
  complete.cancel_restore = [&]() { restore_requested = false; };
  controller_.BindGateComplete(std::move(complete));

  gate.EnsureUnlocked(nullptr); // the reset's own request
  ASSERT_TRUE(shown_.fork_restore_only);
  controller_.OnIdentityPhrase();
  ASSERT_TRUE(shown_.link_paste_mode) << "the phrase page, with no PIN question before it";
  EXPECT_FALSE(shown_.chooser_mode);
  controller_.OnCancel(); // back from the phrase page: the gate's Cancel asks for the fork again
  EXPECT_TRUE(shown_.fork_restore_only) << "the request still stands";
  EXPECT_FALSE(engine.HasVault());
  controller_.OnIdentityBack();
  EXPECT_FALSE(restore_requested);
  EXPECT_TRUE(engine.HasVault()) << "a new, empty vault";
  EXPECT_FALSE(shown_.active);
  std::optional<bool> later;
  gate.EnsureUnlocked([&later](const bool unlocked) { later = unlocked; });
  ASSERT_TRUE(later.has_value());
  EXPECT_TRUE(*later);

  gate.BindPorts({});
  controller_.BindGateComplete({});
  engine.Shutdown();
  std::filesystem::remove_all(dir);
}

// DEV/DESIGN-register-later.md § 8, after an upgrade: a profile that already has a vault never reaches the fork (and so
// never the silent completion): a custom PIN still gets its unlock door, the default PIN still opens silently with the
// same PIN — nothing is made again. (Registered or not decides only the account card, later: AccountGate.)
TEST_F(PinGateControllerTest, AnExistingVaultAfterAnUpgradeNeverReachesTheFork) {
  for (const bool default_pin : {false, true}) {
    SCOPED_TRACE(default_pin ? "default PIN" : "own PIN");
    shown_ = {};
    default_pin_completes_ = 0;
    const auto dir = UniqueDir(default_pin ? "pp_upgrade_default" : "pp_upgrade_own");
    std::filesystem::create_directories(dir);
    ProfileSecretsEngine engine;
    ASSERT_TRUE(engine.Initialize(dir.string()));
    const std::string pin = default_pin ? std::string(kDefaultProfilePin) : std::string("4321");
    ASSERT_TRUE(engine.Unlock(SecretText(pin))); // an earlier version's vault, sealed with that PIN
    engine.Lock();
    ProfileUnlockGate gate;
    gate.BindSecrets(engine);
    int forks = 0;
    bool ready = false;
    ProfileUnlockPorts ports;
    ports.messaging_initialized = []() { return true; };
    ports.messaging_ready = [&ready]() { return ready; };
    ports.ensure_messaging_ready = [&ready]() -> Roe<void> {
      ready = true;
      return {};
    };
    ports.pin_is_default = [default_pin]() { return default_pin; };
    ports.ui.show_identity_fork = [&]() {
      ++forks;
      controller_.OnIdentityForkRequested(false, false);
    };
    ports.ui.show_unlock = [this]() { controller_.ShowUnlock(); };
    ports.ui.dismiss = [this]() { controller_.Dismiss(); };
    gate.BindPorts(std::move(ports));
    gate.BeginDeferredUnlockAfterFirstPresent();
    EXPECT_EQ(forks, 0);
    EXPECT_EQ(default_pin_completes_, 0);
    if (default_pin) {
      EXPECT_TRUE(engine.IsUnlocked()) << "silently, with the same PIN as before";
      EXPECT_FALSE(shown_.active);
    } else {
      EXPECT_TRUE(shown_.unlock_mode) << "the unlock door, as before";
      EXPECT_FALSE(engine.IsUnlocked());
    }
    EXPECT_TRUE(static_cast<bool>(engine.VerifyPin(pin))) << "the PIN is unchanged";
    gate.BindPorts({});
    engine.Shutdown();
    std::filesystem::remove_all(dir);
  }
}

} // namespace
} // namespace pp::dude::present
