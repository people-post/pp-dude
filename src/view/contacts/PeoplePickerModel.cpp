#include "view/contacts/PeoplePickerModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Event.h>

#include <utility>

namespace pp::dude::view {

namespace {

constexpr const char* kModel = "people_picker";

} // namespace

PeoplePickerModel::PeoplePickerModel(PeoplePickerActions actions) : actions_(std::move(actions)) {}

bool PeoplePickerModel::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    if (auto row_handle = ctor.RegisterStruct<PeoplePickerRow>()) {
      row_handle.RegisterMember("id", &PeoplePickerRow::id);
      row_handle.RegisterMember("title", &PeoplePickerRow::title);
      row_handle.RegisterMember("subtitle", &PeoplePickerRow::subtitle);
      row_handle.RegisterMember("selected", &PeoplePickerRow::selected);
      row_handle.RegisterMember("locked", &PeoplePickerRow::locked);
      row_handle.RegisterMember("disabled", &PeoplePickerRow::disabled);
    }
    if (auto item_handle = ctor.RegisterStruct<PeoplePickerPreviewItem>()) {
      item_handle.RegisterMember("icon", &PeoplePickerPreviewItem::icon);
      item_handle.RegisterMember("thumb", &PeoplePickerPreviewItem::thumb);
      item_handle.RegisterMember("label", &PeoplePickerPreviewItem::label);
      item_handle.RegisterMember("grey", &PeoplePickerPreviewItem::grey);
    }
    if (auto member_handle = ctor.RegisterStruct<PeoplePickerMemberRow>()) {
      member_handle.RegisterMember("title", &PeoplePickerMemberRow::title);
    }
    ctor.RegisterArray<std::vector<PeoplePickerRow>>();
    ctor.RegisterArray<std::vector<PeoplePickerMemberRow>>();
    ctor.RegisterArray<std::vector<PeoplePickerPreviewItem>>();
    ctor.Bind("preview_items", &state_.preview_items);
    ctor.Bind("preview_note", &state_.preview_note);
    ctor.Bind("choose_refusal", &state_.choose_refusal);
    ctor.Bind("rows", &state_.rows);
    ctor.Bind("member_summary", &state_.member_summary);
    ctor.Bind("search_query", &state_.search_query);
    ctor.Bind("title", &state_.title);
    ctor.Bind("step", &state_.step);
    ctor.Bind("group_title", &state_.group_title);
    ctor.Bind("group_title_help", &state_.group_title_help);
    ctor.Bind("cta_label", &state_.cta_label);
    ctor.Bind("cta_enabled", &state_.cta_enabled);
    ctor.Bind("empty_hint", &state_.empty_hint);
    ctor.Bind("full_hint", &state_.full_hint);
    ctor.Bind("invite_hint", &state_.invite_hint);
    ctor.Bind("show_checks", &state_.show_checks);
    ctor.Bind("show_cta", &state_.show_cta);
    ctor.Bind("show_add_members", &state_.show_add_members);
    ctor.Bind("show_preview", &state_.show_preview);
    ctor.Bind("preview_text", &state_.preview_text);
    ctor.Bind("choose_mode", &state_.choose_mode);
    ctor.Bind("has_steps", &state_.has_steps);
    ctor.Bind("show_call_video_option", &state_.show_call_video_option);
    ctor.Bind("call_video_allowed", &state_.call_video_allowed);
    const auto call = [](const std::function<void()>& action) {
      return DataEvent<>([&action]() {
        if (action) {
          action();
        }
      });
    };
    ctor.BindEventCallback("toggle_contact", [this](ui::DataModelHandle, ui::Event& ev, const ui::VariantList& args) {
      if (args.empty() || args[0].GetType() != ui::Variant::STRING || !actions_.tap_row) {
        return;
      }
      actions_.tap_row(args[0].Get<ui::String>(), MenuAnchorBelow(ev));
    });
    ctor.BindEventCallback("on_search_changed", call(actions_.search_changed));
    ctor.BindEventCallback("confirm_picker", call(actions_.confirm));
    ctor.BindEventCallback("cancel_picker", call(actions_.cancel));
    ctor.BindEventCallback("back_picker", call(actions_.back));
    ctor.BindEventCallback("create_group", call(actions_.create_group));
    ctor.BindEventCallback("add_members", call(actions_.add_members));
  });
}

void PeoplePickerModel::DirtyAll() {
  auto& host = DataModelHost::Instance();
  for (const char* key : {"rows",         "member_summary",   "search_query",  "title",        "step",
                          "group_title",  "group_title_help", "cta_label",     "cta_enabled",  "empty_hint",
                          "full_hint",    "invite_hint",      "show_checks",   "show_cta",     "show_add_members",
                          "show_preview", "preview_text",     "preview_items", "preview_note", "choose_refusal",
                          "choose_mode",  "has_steps"}) {
    host.Dirty(kModel, key);
  }
}

void PeoplePickerModel::Dirty(const char* key) {
  DataModelHost::Instance().Dirty(kModel, key);
}

} // namespace pp::dude::view
