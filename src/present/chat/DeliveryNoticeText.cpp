#include "present/chat/DeliveryNoticeText.h"
#include "view/ViewSystem.h"

#include "core/people/types/ShortPersonId.h"
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

const char* SendKey(const SendFailure failure, const SendAdvice advice) {
  switch (failure) {
    case SendFailure::RecipientNotOnRelay:
      switch (advice) {
        case SendAdvice::UpdateTheirCardAndResend:
          return "chat.notice.send.recipient_not_found_resend";
        case SendAdvice::UpdateTheirCardOnly:
          return "chat.notice.send.recipient_not_found_update";
        case SendAdvice::None:
        case SendAdvice::UpdateMyCard:
          break;
      }
      return "chat.notice.send.recipient_not_found";
    case SendFailure::SenderNotRegistered:
      // "Update your card first" only where a tap offers it; elsewhere a tap just resends, so only the reason.
      return advice == SendAdvice::UpdateMyCard ? "chat.notice.send.sender_not_registered"
                                                : "chat.notice.send.sender_not_registered_reason";
    case SendFailure::MeshOff:
      return "chat.notice.send.mesh_off";
    case SendFailure::NoAddress:
      return "chat.notice.send.no_address";
    case SendFailure::BackingOff:
      return "chat.notice.send.backing_off";
    case SendFailure::DialBusy:
      return "chat.notice.send.dial_busy";
    case SendFailure::PeerNoAnswer:
      return "chat.notice.send.no_answer";
    case SendFailure::HandshakeFailed:
      return "chat.notice.send.handshake_failed";
    case SendFailure::DirectUnconfirmed:
      return "chat.notice.send.direct_unconfirmed";
    case SendFailure::RelayNotConfigured:
      return "chat.notice.send.relay_not_configured";
    case SendFailure::RelayBusy:
      return "chat.notice.send.relay_busy";
    case SendFailure::RelayRateLimited:
      return "chat.notice.send.relay_rate_limited";
    case SendFailure::RelayUnreachable:
      return "chat.notice.send.relay_unreachable";
    case SendFailure::RelayRejected:
      return "chat.notice.send.relay_rejected";
    case SendFailure::PaymentRequired:
      return "chat.notice.send.payment_required";
    case SendFailure::VersionMismatch:
      return "chat.notice.send.version_mismatch";
    case SendFailure::NotAddedYet:
      return "chat.notice.send.not_added_yet";
    case SendFailure::Unknown:
      break;
  }
  return "chat.notice.send.unknown";
}

} // namespace

std::string ReceiveFailureText(const ReceiveFailure reason, const std::string& peer, const std::string& family) {
  if (reason == ReceiveFailure::GroupInviteNeedsContact) {
    return ViewText("chat.receive_failure.group_invite_needs_contact",
                    {{"peer", peer.empty() ? ViewText("chat.notice.receive.a_peer") : ShortPersonId(peer)}});
  }
  if (reason == ReceiveFailure::NeedsUpdate) {
    // Who must update: this app (the sender's is newer). No peer: another device of ours.
    return peer.empty() ? ViewText("chat.notice.receive.needs_update_device")
                        : ViewText("chat.notice.receive.needs_update", {{"peer", ShortPersonId(peer)}});
  }
  const std::string who = peer.empty() ? ViewText("chat.notice.receive.a_peer") : ShortPersonId(peer);
  const std::string why = reason == ReceiveFailure::ApplyFailed && !family.empty()
                              ? ViewText("chat.receive_failure.apply_failed_family", {{"family", family}})
                              : ViewText(std::string("chat.receive_failure.") + ReceiveFailureWire(reason));
  return ViewText("chat.notice.receive_failed", {{"peer", who}, {"reason", why}});
}

std::string SendFailureText(const SendFailure failure, const SendAdvice advice) {
  return ViewText(SendKey(failure, advice));
}

std::string SendFailureReasonText(const std::optional<SendFailure>& reason, const SendMarkTap::Refusal refusal,
                                  const SendAdvice advice) {
  switch (refusal) {
    case SendMarkTap::Refusal::None:
      break;
    case SendMarkTap::Refusal::ThisKind:
      return reason ? ViewText("chat.send.reason_then", {{"reason", SendFailureText(*reason, advice)},
                                                         {"then", ViewText("chat.send.not_resendable")}})
                    : ViewText("chat.send.not_resendable");
  }
  return reason ? SendFailureText(*reason, advice) : ViewText("chat.send.not_sent");
}

std::string GroupMembersMissedText() {
  return ViewText("chat.notice.group_members_missed");
}

std::string DeliveryNoticeText(const DeliveryNotice& notice) {
  switch (notice.kind) {
    case DeliveryNotice::Kind::SendFailed:
      return SendFailureText(notice.send);
    case DeliveryNotice::Kind::GroupMembersMissed:
      return GroupMembersMissedText();
    case DeliveryNotice::Kind::ReceiveFailed:
      return ReceiveFailureText(notice.receive, notice.peer, notice.family);
  }
  return {};
}

} // namespace pp::dude::present
