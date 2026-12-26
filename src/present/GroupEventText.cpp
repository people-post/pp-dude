#include "present/GroupEventText.h"

#include "i18n/LocalizationService.h"
#include "calls_binding/CallMessages.h"
#include "conversation/GroupMembershipCodec.h"

#include <functional>
#include <string_view>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

/** `value` on one line: a line break in a name or a title (\r, \n, U+2028, U+2029) becomes a space. */
std::string OneLine(const std::string& value) {
  std::string out;
  out.reserve(value.size());
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '\r' || value[i] == '\n') {
      out.push_back(' ');
    } else if (value.compare(i, 3, "\xE2\x80\xA8") == 0 || value.compare(i, 3, "\xE2\x80\xA9") == 0) {
      out.push_back(' ');
      i += 2;
    } else {
      out.push_back(value[i]);
    }
  }
  return out;
}

/**
 * `{name}`, `{title}` and `{by}` in `templ` replaced in one pass, so a value that holds another marker stays as it is,
 * and each on one line (OneLine): a person's name or title never starts a line of its own.
 */
std::string FillOnce(const std::string& templ, const std::string& name, const std::string& title,
                     const std::string& by = {}) {
  const std::pair<const char*, const std::string*> markers[] = {{"{name}", &name}, {"{title}", &title}, {"{by}", &by}};
  std::string out;
  for (size_t i = 0; i < templ.size();) {
    bool filled = false;
    for (const auto& [marker, value] : markers) {
      const size_t length = std::char_traits<char>::length(marker);
      if (templ.compare(i, length, marker) == 0) {
        out += OneLine(*value);
        i += length;
        filled = true;
        break;
      }
    }
    if (!filled) {
      out.push_back(templ[i++]);
    }
  }
  return out;
}

/** Most changes a lost-changes line names one by one; the rest are counted. */
constexpr size_t kLostChangesNamed = 3;

/**
 * A device's own line on its changes the group does not show: the heading, then one sentence per change, the first
 * kLostChangesNamed of them, then how many more. Each says what holds now, never why.
 */
std::vector<std::string> LostChangesLines(
    const GroupMembershipCodec::GroupChangesLostPayload& lost,
    const std::function<std::string(const std::string& account_id)>& member_name) {
  using Kind = GroupMembershipCodec::LostChange::Kind;
  std::vector<std::string> out = {Tr("chat.group_event.lost.title")};
  size_t named = 0;
  for (const GroupMembershipCodec::LostChange& change : lost.lost) {
    if (named == kLostChangesNamed) {
      break;
    }
    std::string sentence;
    switch (change.kind) {
      case Kind::Add:
        sentence = FillOnce(Tr(change.by_link ? "chat.group_event.lost.add_by_link" : "chat.group_event.lost.add"),
                            member_name(change.member), "");
        break;
      case Kind::Remove:
        sentence = FillOnce(Tr("chat.group_event.lost.remove"), member_name(change.member), "");
        break;
      case Kind::Rename:
        sentence = FillOnce(Tr("chat.group_event.lost.rename"), "", change.title);
        break;
      case Kind::LinkAdd:
        sentence = Tr("chat.group_event.lost.link_add");
        break;
      case Kind::LinkRevoke:
        sentence = Tr("chat.group_event.lost.link_revoke");
        break;
      case Kind::Other:
        sentence = Tr("chat.group_event.lost.other");
        break;
    }
    out.push_back(std::move(sentence));
    ++named;
  }
  if (const size_t more = lost.lost.size() - named; more > 0) {
    out.push_back(more == 1 ? Tr("chat.group_event.lost.more.one")
                            : Tr("chat.group_event.lost.more", {{"count", std::to_string(more)}}));
  }
  return out;
}

} // namespace

std::optional<std::string> GroupEventText(const ThreadMessage& message,
                                          const std::function<std::string(const std::string& account_id)>& member_name,
                                          const std::string& local_account) {
  const auto type = GroupMembershipCodec::ControlTypeFromMessage(message);
  if (!type || !member_name) {
    return std::nullopt;
  }
  const auto is_self = [&local_account](const std::string& account) {
    return !account.empty() && account == local_account;
  };
  // `key` for someone else (their name in it), `you_key` when it is this account (none: same line for everyone).
  const auto line = [&](const char* key, const char* you_key, const std::string& account,
                        const std::string& title = {}) -> std::optional<std::string> {
    if (account.empty()) {
      return std::nullopt;
    }
    if (you_key && is_self(account)) {
      return FillOnce(Tr(you_key), "", title);
    }
    return FillOnce(Tr(key), member_name(account), title);
  };
  switch (*type) {
    case GroupMembershipControlType::MemberJoined: {
      auto joined = GroupMembershipCodec::DecodeMemberJoinedFromMessage(message);
      if (!joined) {
        return std::nullopt;
      }
      if (joined->context == kGroupInviteContextLiveSession && is_self(joined->member_identity)) {
        return Tr("chat.group_event.made_in_call"); // G022: the first line, the maker's or the joiner's
      }
      if (joined->role == MemberRole::Owner && is_self(joined->member_identity)) {
        return Tr("chat.group_event.created");
      }
      if (joined->by_link && !joined->added_by.empty() && joined->added_by != joined->member_identity) {
        // G021: whose link let them in ("Carol joined by Alice's link").
        if (is_self(joined->member_identity)) {
          return FillOnce(Tr("chat.group_event.you_joined_by_link"), "", "", member_name(joined->added_by));
        }
        if (is_self(joined->added_by)) {
          return FillOnce(Tr("chat.group_event.joined_by_your_link"), member_name(joined->member_identity), "");
        }
        return FillOnce(Tr("chat.group_event.joined_by_link"), member_name(joined->member_identity), "",
                        member_name(joined->added_by));
      }
      if (!joined->added_by.empty() && joined->added_by != joined->member_identity) {
        // G019 5: who brought them in ("Alice added Carol").
        if (is_self(joined->member_identity)) {
          return FillOnce(Tr("chat.group_event.added_you"), "", "", member_name(joined->added_by));
        }
        if (is_self(joined->added_by)) {
          return FillOnce(Tr("chat.group_event.you_added"), member_name(joined->member_identity), "");
        }
        return FillOnce(Tr("chat.group_event.added"), member_name(joined->member_identity), "",
                        member_name(joined->added_by));
      }
      return line("chat.group_event.joined", "chat.group_event.you_joined", joined->member_identity);
    }
    case GroupMembershipControlType::MemberRemoved: {
      auto removed = GroupMembershipCodec::DecodeMemberRemovedFromMessage(message);
      if (!removed) {
        return std::nullopt;
      }
      if (removed->removed_by.empty() || removed->removed_by == removed->member_identity) {
        return line("chat.group_event.removed", "chat.group_event.you_removed", removed->member_identity);
      }
      // G020: who removed them (the owner, or an admin).
      if (is_self(removed->member_identity)) {
        return FillOnce(Tr("chat.group_event.you_removed_by"), "", "", member_name(removed->removed_by));
      }
      if (is_self(removed->removed_by)) {
        return FillOnce(Tr("chat.group_event.you_removed_member"), member_name(removed->member_identity), "");
      }
      return FillOnce(Tr("chat.group_event.removed_by"), member_name(removed->member_identity), "",
                      member_name(removed->removed_by));
    }
    case GroupMembershipControlType::MemberLeft: {
      auto left = GroupMembershipCodec::DecodeMemberLeftFromMessage(message);
      return left ? line("chat.group_event.left", "chat.group_event.you_left", left->member_identity) : std::nullopt;
    }
    case GroupMembershipControlType::GroupRenamed: {
      auto renamed = GroupMembershipCodec::DecodeGroupRenamedFromMessage(message);
      return renamed ? line("chat.group_event.renamed", "chat.group_event.you_renamed", message.sender_contact_id,
                            renamed->title)
                     : std::nullopt;
    }
    case GroupMembershipControlType::GroupPictureChanged: {
      // A device's own line; the sender is who set or took away the picture.
      auto changed = GroupMembershipCodec::DecodeGroupPictureChangedFromMessage(message);
      if (!changed) {
        return std::nullopt;
      }
      return changed->taken_away ? line("chat.group_event.picture_removed", "chat.group_event.you_picture_removed",
                                        message.sender_contact_id)
                                 : line("chat.group_event.picture_changed", "chat.group_event.you_picture_changed",
                                        message.sender_contact_id);
    }
    case GroupMembershipControlType::OwnerTransferred: {
      auto transferred = GroupMembershipCodec::DecodeOwnerTransferredFromMessage(message);
      if (!transferred) {
        return std::nullopt;
      }
      return transferred->leave_previous
                 ? line("chat.group_event.owner_left", "chat.group_event.you_owner_left",
                        transferred->new_owner_identity)
                 : line("chat.group_event.owner", "chat.group_event.you_owner", transferred->new_owner_identity);
    }
    case GroupMembershipControlType::MemberRoleChanged: {
      auto changed = GroupMembershipCodec::DecodeMemberRoleChangedFromMessage(message);
      if (!changed) {
        return std::nullopt;
      }
      return changed->role == MemberRole::Admin
                 ? line("chat.group_event.made_admin", "chat.group_event.you_made_admin", changed->member_identity)
                 : line("chat.group_event.admin_removed", "chat.group_event.you_admin_removed",
                        changed->member_identity);
    }
    case GroupMembershipControlType::GroupPresetChanged: {
      auto changed = GroupMembershipCodec::DecodeGroupPresetChangedFromMessage(message);
      if (!changed) {
        return std::nullopt;
      }
      return Tr(changed->preset == GroupPreset::Managed ? "chat.group_event.preset_managed"
                                                        : "chat.group_event.preset_open");
    }
    case GroupMembershipControlType::GroupInviteDecline:
      return line("chat.group_event.declined", nullptr, message.sender_contact_id);
    case GroupMembershipControlType::GroupDissolved: {
      // The sender is the owner; same words as the transcript line.
      if (message.sender_contact_id == kLocalSelfContactId || is_self(message.sender_contact_id)) {
        return Tr("chat.group.dissolved_by_you");
      }
      const std::string name =
          message.sender_contact_id.empty() ? std::string() : member_name(message.sender_contact_id);
      return name.empty() ? Tr("chat.group.dissolved_line_unnamed") : Tr("chat.group.dissolved_line", {{"name", name}});
    }
    case GroupMembershipControlType::GroupInviteRefused: {
      auto refused = GroupMembershipCodec::DecodeInviteResponseFromMessage(message);
      return Tr(refused && refused->reason == kInviteRefusedNotAllowed ? "chat.group_event.not_added"
                                                                       : "chat.group_event.full");
    }
    case GroupMembershipControlType::GroupChangesLost:
      // A device's own line: here its heading; the transcript adds a line per change (GroupChangesLostLines).
      return GroupMembershipCodec::DecodeGroupChangesLostFromMessage(message)
                 ? std::optional<std::string>(Tr("chat.group_event.lost.title"))
                 : std::nullopt;
    case GroupMembershipControlType::GroupForked:
      // Both threads hold the event; the stored text says which side this is.
      if (message.text == "Forked from group") {
        return Tr("chat.group_event.forked_from");
      }
      return line("chat.group_event.forked", "chat.group_event.you_forked", message.sender_contact_id);
    default:
      return std::nullopt;
  }
}

std::optional<std::vector<std::string>> GroupChangesLostLines(
    const ThreadMessage& message, const std::function<std::string(const std::string& account_id)>& member_name) {
  if (GroupMembershipCodec::ControlTypeFromMessage(message) != GroupMembershipControlType::GroupChangesLost ||
      !member_name) {
    return std::nullopt;
  }
  auto lost = GroupMembershipCodec::DecodeGroupChangesLostFromMessage(message);
  if (!lost) {
    return std::nullopt;
  }
  return LostChangesLines(*lost, member_name);
}

bool IsStoredGroupEventText(const std::string& preview) {
  static const char* const kExact[] = {"Member joined the group",
                                       "You joined the group",
                                       "Owner created the group",
                                       kGroupMadeInLiveSessionLine,
                                       "Member removed",
                                       "Member left",
                                       "Group ownership transferred",
                                       "Ownership transferred; previous owner left",
                                       "The group is full: you were not added",
                                       "You were not added to the group",
                                       "Group forked",
                                       "Forked from group",
                                       "Invitation declined",
                                       "Group dissolved",
                                       "Member made admin",
                                       "Member no longer admin",
                                       "Group set to managed",
                                       "Group set to open",
                                       "Group picture changed",
                                       "Group picture removed",
                                       "Some of your changes aren't in the group"};
  for (const char* text : kExact) {
    if (preview == text) {
      return true;
    }
  }
  return preview.rfind("Group renamed to ", 0) == 0;
}

bool IsStoredCallPreview(const std::string& preview) {
  return preview == "Voice call" || preview == "Video call";
}

CallRowLook CallRowLookOf(const CallSummaryRow& row) {
  using Outcome = CallSummaryRow::Outcome;
  CallRowLook look;
  std::string outcome;
  switch (row.outcome) {
    case Outcome::Connected:
      look.icon = row.ours ? "phone-outgoing" : "phone-incoming";
      outcome = row.duration;
      break;
    case Outcome::NoAnswer:
      look.icon = "phone-outgoing";
      outcome = Tr("call.row.no_answer");
      break;
    case Outcome::Cancelled:
      look.icon = "phone-outgoing";
      outcome = Tr("call.row.cancelled");
      break;
    case Outcome::Missed:
      look.icon = "phone-x";
      outcome = Tr("call.row.missed");
      break;
    case Outcome::Declined:
      look.icon = "phone-x";
      outcome = Tr("call.row.declined");
      break;
    case Outcome::DeclinedByPeer:
      look.icon = "phone-x";
      outcome = Tr("call.row.declined_by_peer");
      break;
    case Outcome::Failed:
      look.icon = "phone-x";
      outcome = Tr("call.row.failed");
      break;
  }
  look.text = outcome;
  if (row.video) {
    look.icon.replace(0, 5, "video"); // the camera family mirrors the phone family: video-outgoing / -incoming / -x
  }
  if (row.group) {
    look.text = Tr("call.row.group") + " · " + look.text;
  }
  return look;
}

std::optional<CallPreview> StoredCallPreview(const ThreadMessage& latest) {
  if (latest.content_type != ChatContentType::System || !IsStoredCallPreview(latest.text)) {
    return std::nullopt;
  }
  if (const auto row = calls_binding::CallSummaryRowOf(latest)) {
    const CallRowLook look = CallRowLookOf(*row);
    return CallPreview{look.text, look.icon};
  }
  return CallPreview{Tr(latest.text == "Video call" ? "call.title.video" : "call.title.voice"), std::string()};
}

std::optional<std::string> StoredSystemLineText(const std::string& stored) {
  static constexpr std::string_view kJoined = "You joined ";
  static constexpr std::string_view kDeclined = "You declined ";
  if (stored == "Accepted group invitation") {
    return Tr("chat.group_invite.accepted_unnamed");
  }
  if (stored == "Declined group invitation") {
    return Tr("chat.group_invite.declined_unnamed");
  }
  if (stored == "You blocked the inviter") {
    return Tr("chat.group_invite.blocked");
  }
  if (stored == "Noted — you can keep chatting with people who are online.") {
    return Tr("chat.group_owner_unreachable.resolved");
  }
  if (stored == "New messages stay on this device.") {
    return Tr("chat.psk_rotate_self.lock");
  }
  if (stored == "Chat key updated.") {
    return Tr("chat.psk_rotate_self.rekey");
  }
  if (stored.rfind("Owner hasn’t been reachable", 0) == 0) {
    return Tr("chat.group_owner_unreachable.title");
  }
  // "You joined {title}" / "You declined {title}"; the bare "You joined the group" is a group event (above).
  if (stored.size() > kJoined.size() && stored.rfind(kJoined, 0) == 0 && stored != "You joined the group") {
    return Tr("chat.group_invite.joined", {{"group", stored.substr(kJoined.size())}});
  }
  if (stored.size() > kDeclined.size() && stored.rfind(kDeclined, 0) == 0) {
    return Tr("chat.group_invite.declined", {{"group", stored.substr(kDeclined.size())}});
  }
  return std::nullopt;
}

} // namespace pp::dude::present
