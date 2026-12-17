#include "view/chat/AskAiModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/base/StringUtilities.h>
#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/ElementText.h>
#include <ui/dom/SelectionController.h>
#include <ui/widgets/ElementFormControlTextArea.h>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace pp::dude::view {

namespace {

constexpr const char* kModel = "ask_ai";
constexpr const char* kScrollId = "ask-ai-scroll";

bool IsBlockTag(const std::string& tag) {
  static const char* const kBlocks[] = {"p",  "div", "li",  "ul", "ol", "h1",         "h2",   "h3",
                                        "h4", "h5",  "pre", "tr", "br", "blockquote", "table"};
  return std::any_of(std::begin(kBlocks), std::end(kBlocks), [&tag](const char* block) { return tag == block; });
}

void EndLine(std::string& out) {
  if (!out.empty() && out.back() != '\n') {
    out += '\n';
  }
}

void CollectText(ui::Element* element, std::string& out, const bool keep_space) {
  if (!element) {
    return;
  }
  if (auto* text = ui_dynamic_cast<ui::ElementText*>(element)) {
    const std::string raw = ui::StringUtilities::DecodeRml(text->GetText()).c_str();
    if (keep_space) {
      out += raw;
      return;
    }
    // Source whitespace collapses to one space, as the engine draws it.
    for (const char c : raw) {
      if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
        if (!out.empty() && out.back() != ' ' && out.back() != '\n') {
          out += ' ';
        }
      } else {
        out += c;
      }
    }
    return;
  }
  const std::string tag = element->GetTagName().c_str();
  const bool block = IsBlockTag(tag);
  if (block) {
    EndLine(out);
  }
  const bool keep = keep_space || tag == "pre";
  for (int i = 0; i < element->GetNumChildren(); ++i) {
    CollectText(element->GetChild(i), out, keep);
  }
  if (block) {
    EndLine(out);
  }
}

/** Runs `fn` when it is set. */
template <typename Fn, typename... Args>
void Run(const Fn& fn, Args&&... args) {
  if (fn) {
    fn(std::forward<Args>(args)...);
  }
}

} // namespace

std::string AskAiBubblePlainText(ui::Element* row) {
  std::string out;
  CollectText(row, out, /*keep_space=*/false);
  while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) {
    out.pop_back();
  }
  size_t start = 0;
  while (start < out.size() && (out[start] == '\n' || out[start] == ' ')) {
    ++start;
  }
  return out.substr(start);
}

std::optional<std::string> AskAiBubbleText(const ContextMenuRequest& request) {
  if (!request.target) {
    return std::nullopt;
  }
  ui::Element* row = nullptr;
  ui::Element* scroll = nullptr;
  for (ui::Element* element = request.target; element; element = element->GetParentNode()) {
    if (!row && element->IsClassSet("ask-ai-row")) {
      row = element;
    }
    if (element->GetId() == kScrollId) {
      scroll = element;
      break;
    }
  }
  if (!row || !scroll) {
    return std::nullopt;
  }
  std::string text;
  if (request.context) {
    if (ui::SelectionController* selection = request.context->GetSelectionController()) {
      text = selection->GetSelectedText().c_str();
    }
  }
  if (text.empty()) {
    text = AskAiBubblePlainText(row);
  }
  return text;
}

bool AskAiModel::Register(ui::Context* context) {
  context_ = context;
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    if (auto row = ctor.RegisterStruct<AskAiRow>()) {
      row.RegisterMember("id", &AskAiRow::id);
      row.RegisterMember("user", &AskAiRow::user);
      row.RegisterMember("content_rml", &AskAiRow::content_rml);
    }
    ctor.RegisterArray<std::vector<AskAiRow>>();
    ctor.Bind("support", &view_.support);
    ctor.Bind("support_waiting", &view_.support_waiting);
    ctor.Bind("support_slow", &view_.support_slow);
    ctor.Bind("support_note", &view_.support_note);
    ctor.Bind("open_chat_title", &view_.open_chat_title);
    ctor.Bind("privacy_text", &view_.privacy_text);
    ctor.Bind("placeholder_text", &view_.placeholder_text);
    ctor.Bind("show_intro", &view_.show_intro);
    ctor.Bind("rows", &view_.rows);
    ctor.Bind("thinking", &view_.thinking);
    ctor.Bind("queued_text", &view_.queued_text);
    ctor.Bind("error", &view_.error);
    ctor.Bind("show_support", &view_.show_support);
    ctor.Bind("draft", &view_.draft);
    ctor.Bind("show_media", &view_.show_media);
    ctor.Bind("has_picture", &view_.has_picture);
    ctor.Bind("picture_preparing", &view_.picture_preparing);
    ctor.Bind("picture_src", &view_.picture_src);
    ctor.BindEventCallback("ask_ai_attach", DataEventAt([this](ui::Event& ev) {
                             ui::Element* anchor = ev.GetCurrentElement();
                             if (!anchor || !actions_.attach_menu) {
                               return;
                             }
                             std::vector<ContextMenuAction> items = actions_.attach_menu();
                             if (items.empty()) {
                               return;
                             }
                             ContextMenuHost::Instance().ShowActionsPopoverLeftAligned(anchor, std::move(items), {},
                                                                                       /*above=*/true);
                           }));
    ctor.BindEventCallback("ask_ai_emoji", DataEvent([this] { Run(actions_.emoji); }));
    ctor.BindEventCallback("ask_ai_remove_picture", DataEvent([this] { Run(actions_.remove_picture); }));
    ctor.BindEventCallback("ask_ai_send", DataEvent([this] { Run(actions_.send); }));
    ctor.BindEventCallback("ask_ai_intro_seen", DataEvent([this] { Run(actions_.intro_seen); }));
    ctor.BindEventCallback("ask_ai_support", DataEvent([this] { Run(actions_.support); }));
    ctor.BindEventCallback("ask_ai_own_ai_help", DataEvent([this] { Run(actions_.own_ai_help); }));
    ctor.BindEventCallback("ask_ai_open_in_chat", DataEvent([this] { Run(actions_.open_in_chat); }));
    // The answers' own buttons and links (their markup is the chat's, bound to this model here).
    ctor.BindEventCallback("send_chat_action",
                           DataEvent<std::string, int>([this](const std::string& entry_id, const int index) {
                             Run(actions_.run_action, entry_id, index);
                           }));
    ctor.BindEventCallback("open_chat_link",
                           DataEvent<std::string, int>([this](const std::string& entry_id, const int index) {
                             Run(actions_.open_link, entry_id, index);
                           }));
  });
}

void AskAiModel::Dirty(const char* field) {
  if (context_) {
    DataModelHost::Instance().Dirty(kModel, field);
  }
}

void AskAiModel::DirtyAll() {
  if (context_) {
    DataModelHost::Instance().DirtyAll(kModel);
  }
}

void AskAiModel::ShowInputText(const std::string& text) {
  if (!context_ || context_->GetNumDocuments() == 0) {
    return;
  }
  if (auto* input =
          ui_dynamic_cast<ui::ElementFormControlTextArea*>(context_->GetDocument(0)->GetElementById("ask-ai-input"))) {
    input->SetValue(text.c_str());
    const ui::String value = input->GetValue();
    const int end = ui::StringUtilities::ConvertByteOffsetToCharacterOffset(value, static_cast<int>(value.size()));
    input->SetSelectionRange(end, end);
  }
}

void AskAiModel::Tick(int& scroll_frames) {
  if (!context_ || context_->GetNumDocuments() == 0) {
    return;
  }
  SyncComposerClear(scroll_frames);
  if (scroll_frames > 0) {
    --scroll_frames;
    if (ui::Element* scroll = context_->GetDocument(0)->GetElementById(kScrollId)) {
      scroll->SetScrollTop(scroll->GetScrollHeight());
    }
  }
}

void AskAiModel::SyncComposerClear(int& scroll_frames) {
  ui::ElementDocument* doc = context_->GetDocument(0);
  ui::Element* bar = doc->GetElementById("ask-ai-composer");
  ui::Element* clear = doc->GetElementById("ask-ai-scroll-end");
  ui::Element* scroll = doc->GetElementById(kScrollId);
  if (!bar || !clear || !scroll) {
    return;
  }
  const float bar_px = bar->GetOffsetHeight();
  if (bar_px <= 0.f || std::abs(clear->GetOffsetHeight() - bar_px) < 0.5f) {
    return;
  }
  const float ratio =
      context_->GetDensityIndependentPixelRatio() > 0.f ? context_->GetDensityIndependentPixelRatio() : 1.f;
  // At the newest bubble (or not yet laid out) it stays there as the bar grows; read further up, it stays put.
  const float from_end = scroll->GetScrollHeight() - scroll->GetClientHeight() - scroll->GetScrollTop();
  clear->SetProperty("height", std::to_string(bar_px / ratio) + "dp");
  if (from_end <= 64.f * ratio) {
    scroll_frames = std::max(scroll_frames, 2);
  }
}

} // namespace pp::dude::view
