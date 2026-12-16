#include "view/chat/PictureSendPage.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

#include <algorithm>
#include "view/types/Names.h"

namespace pp::dude::view {

bool PictureSendPage::Register(ui::Context* context, PictureSendState& state, PictureSendActions actions) {
  context_ = context;
  actions_ = std::move(actions);
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "picture_send", [this, &state](ui::DataModelConstructor& ctor) {
    if (auto cell = ctor.RegisterStruct<PictureSendCell>()) {
      cell.RegisterMember("index", &PictureSendCell::index);
      cell.RegisterMember("thumb_src", &PictureSendCell::thumb_src);
      cell.RegisterMember("ready", &PictureSendCell::ready);
      cell.RegisterMember("current", &PictureSendCell::current);
      cell.RegisterMember("too_large", &PictureSendCell::too_large);
      cell.RegisterMember("is_file", &PictureSendCell::is_file);
      cell.RegisterMember("name", &PictureSendCell::name);
      cell.RegisterMember("size_label", &PictureSendCell::size_label);
      cell.RegisterMember("ext", &PictureSendCell::ext);
      cell.RegisterMember("kind", &PictureSendCell::kind);
      cell.RegisterMember("iw", &PictureSendCell::iw);
      cell.RegisterMember("ih", &PictureSendCell::ih);
      cell.RegisterMember("ml", &PictureSendCell::ml);
      cell.RegisterMember("mt", &PictureSendCell::mt);
    }
    ctor.RegisterArray<std::vector<PictureSendCell>>();
    ctor.Bind("ps_title", &state.title);
    ctor.Bind("ps_cells", &state.cells);
    ctor.Bind("ps_show_strip", &state.show_strip);
    ctor.Bind("ps_current_src", &state.current_src);
    ctor.Bind("ps_current_ready", &state.current_ready);
    ctor.Bind("ps_image_w", &state.image_w);
    ctor.Bind("ps_image_h", &state.image_h);
    ctor.Bind("ps_current_preparing", &state.current_preparing);
    ctor.Bind("ps_current_video", &state.current_video);
    ctor.Bind("ps_current_too_large", &state.current_too_large);
    ctor.Bind("ps_current_is_file", &state.current_is_file);
    ctor.Bind("ps_current_name", &state.current_name);
    ctor.Bind("ps_current_size", &state.current_size);
    ctor.Bind("ps_current_ext", &state.current_ext);
    ctor.Bind("ps_current_kind", &state.current_kind);
    ctor.Bind("ps_show_original", &state.show_original);
    ctor.Bind("ps_allow_original", &state.allow_original);
    ctor.Bind("ps_desktop", &state.desktop);
    ctor.Bind("ps_recipient", &state.recipient);
    ctor.Bind("ps_recipient_prefix", &state.recipient_prefix);
    ctor.Bind("ps_recipient_name", &state.recipient_name);
    ctor.Bind("ps_recipient_suffix", &state.recipient_suffix);
    ctor.Bind("ps_recipient_initial", &state.recipient_initial);
    ctor.Bind("ps_has_items", &state.has_items);
    ctor.Bind("ps_text", &state.text);
    ctor.Bind("ps_original", &state.original);
    ctor.Bind("ps_size_label", &state.size_label);
    ctor.Bind("ps_send_label", &state.send_label);
    ctor.Bind("ps_can_send", &state.can_send);
    const auto run = [this](std::function<void()> PictureSendActions::* port) {
      return DataEvent([this, port] {
        if (actions_.*port) {
          (actions_.*port)();
        }
      });
    };
    ctor.BindEventCallback("ps_back", run(&PictureSendActions::back));
    ctor.BindEventCallback("ps_send", run(&PictureSendActions::send));
    ctor.BindEventCallback("ps_remove", run(&PictureSendActions::remove));
    ctor.BindEventCallback("ps_select", DataEvent<int>([this](const int index) {
                             if (actions_.select) {
                               actions_.select(index);
                             }
                           }));
    ctor.BindEventCallback("ps_toggle_original", run(&PictureSendActions::toggle_original));
    ctor.BindEventCallback("ps_play", run(&PictureSendActions::play));
    ctor.BindEventCallback("ps_press", DataEventAt([this](ui::Event& ev) {
                             if (actions_.press) {
                               actions_.press(ev.GetParameter<int>("mouse_x", 0));
                             }
                           }));
    ctor.BindEventCallback("ps_release", DataEventAt([this](ui::Event& ev) {
                             if (actions_.release) {
                               actions_.release(ev.GetParameter<int>("mouse_x", 0));
                             }
                           }));
  });
}

void PictureSendPage::Dirty() const {
  if (context_) {
    DataModelHost::Instance().DirtyAll("picture_send");
  }
}

std::optional<SizeDp> PictureSendPage::StageSize() const {
  ui::ElementDocument* doc = context_ ? context_->GetDocument(0) : nullptr;
  ui::Element* stage = doc ? doc->GetElementById("ps-stage") : nullptr;
  if (!stage) {
    return std::nullopt;
  }
  const float dpr = std::max(context_->GetDensityIndependentPixelRatio(), 0.5f);
  const ui::Vector2f size = stage->GetBox().GetSize(ui::BoxArea::Content) / dpr; // boxes are in pixels
  return SizeDp{size.x, size.y};
}

float PictureSendPage::WindowWidthDp() const {
  if (!context_) {
    return 0.f;
  }
  return static_cast<float>(context_->GetDimensions().x) / std::max(context_->GetDensityIndependentPixelRatio(), 0.5f);
}

} // namespace pp::dude::view
