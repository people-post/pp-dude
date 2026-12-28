#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "messaging/hub/ConversationsFacade.h"
#include "platform/CameraCapture.h"
#include "present/chat/AttachDropPaste.h"
#include "present/chat/AttachmentSends.h"
#include "present/chat/CameraCaptureFlow.h"
#include "present/chat/PictureSends.h"
#include "present/types/Names.h"
#include "view/ContextMenuHost.h"
#include "view/TapAnchor.h"
#include "view/chat/ChatScreenState.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pp::dude::present {

/** What the ways a file comes in need from the chat screen (ChatController). UI thread. */
class AttachPickersHost {
public:
  virtual ~AttachPickersHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual bool MessagingIsReady() const = 0;
  /** One up each time messaging is wired or goes away (a result of another session is dropped). */
  virtual uint64_t MessagingSession() const = 0;
  virtual const std::string& ActiveThreadId() const = 0;
  /** The composer sends to an AI thread: an open AI thread, or Home. */
  virtual bool InAiComposerContext() const = 0;
  /** The one "an attachment is on its way" check (ChatController::AttachmentBusy). */
  virtual bool SendSlotBusy() const = 0;
  /** B236: `thread_id` sends nothing for now; the pill says why. True = refused. */
  virtual bool SendRefusedWhileHeld(const std::string& thread_id) = 0;
  /** A phone or a tablet (the floating card, not the small menu). */
  virtual bool PickersTouchPlatform() const = 0;
  /** An AI conversation's "+": the Home composer's card, and its picture entry. */
  virtual std::vector<ContextMenuAction> PickersAiAttachMenu() = 0;
  virtual void PickersAttachAiImage() = 0;
  /** "Contact card": the picker of saved contacts; what is picked goes into `thread_id`. */
  virtual void OpenContactCardPicker(const std::string& thread_id) = 0;
};

/**
 * The ways a file comes in: the "+" menus (a phone's card, a computer's file dialog), the pickers, the photo library
 * (one picture with its "Send / Send original" choice, or the iPhone's several into PictureSends), the camera, and the
 * contact card entry. Each picker opening is a pick of AttachmentSends; what comes back goes to AttachmentSends (one
 * file), PictureSends (the library's batch) or the intake (a computer's files).
 *
 * UI thread.
 */
class AttachPickers : public Module {
public:
  /** `chat`: the composer's state, read only. */
  AttachPickers(AttachPickersHost& host, const ChatScreenState& chat, AttachmentSends& sends, PictureSends& pictures,
                AttachDropPaste& intake);

  /**
   * The "+" of the chat's composer (`button`: where it was tapped; none: a shortcut): a phone's card or small menu,
   * a computer's file dialog (up to nine into the send preview), an AI conversation's picture entry.
   */
  void OnAttachFile(const MenuButton* button = nullptr);
  /** The camera icon: iOS opens the system camera at once; Android first asks "Take a photo / Record a video". */
  void OnAttachCapture(const MenuButton* button = nullptr);
  /** Phones: "Photo / File / Cancel" before a picker (both composers). */
  void ShowAttachChoice(std::function<void()> photo, std::function<void()> file);

private:
  void OpenCameraCapture(CameraCaptureKind kind);
  /** `pick_serial`: the camera's pick (a video sent from it carries it on until its bubble). */
  CaptureFlowPorts MakeCaptureFlowPorts(uint64_t pick_serial, const std::string& thread_id);
  /** After a picture is picked: "Send" (shrunk), "Send original", Cancel. */
  void ShowPictureSendChoice(std::string path, const std::string& thread_id);

  AttachPickersHost& host_;
  const ChatScreenState& chat_;
  AttachmentSends& sends_;
  PictureSends& pictures_;
  AttachDropPaste& intake_;
  /** Where the attach menu ends: just above the attach button (B90), refreshed on each tap. */
  int attach_menu_x_ = 12;
  int attach_menu_y_ = 120;
};

} // namespace pp::dude::present
