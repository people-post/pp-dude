#include "view/settings/UiPerfModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/RmlMount.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>

namespace pp::dude::view {

namespace {
constexpr const char* kModel = "ui_perf";

ui::DataEventFunc Call(const std::function<void()>& action) {
  return DataEvent<>([&action]() {
    if (action) {
      action();
    }
  });
}
} // namespace

bool UiPerfModel::Register(ui::Context* context) {
  if (!context) {
    return false;
  }
  context_ = context;
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    if (auto row = ctor.RegisterStruct<UiPerfRow>()) {
      row.RegisterMember("line1", &UiPerfRow::line1);
      row.RegisterMember("line2", &UiPerfRow::line2);
      row.RegisterMember("mine", &UiPerfRow::mine);
    }
    ctor.RegisterArray<std::vector<UiPerfRow>>();
    ctor.Bind("rows", &view_.rows);
    ctor.Bind("bars_translucent", &view_.bars_translucent);
    ctor.Bind("anim_on", &view_.anim_on);
    ctor.Bind("stress", &view_.stress);
    ctor.Bind("stats_live", &view_.stats_live);
    ctor.Bind("stats_last", &view_.stats_last);
    ctor.BindEventCallback("toggle_bars", Call(actions_.toggle_bars));
    ctor.BindEventCallback("toggle_anim", Call(actions_.toggle_anim));
    ctor.BindEventCallback("toggle_stress", Call(actions_.toggle_stress));
    ctor.BindEventCallback("close_ui_perf", Call(actions_.close));
  });
}

void UiPerfModel::DirtyAll() {
  DataModelHost::Instance().DirtyAll(kModel);
}

void UiPerfModel::Dirty(const char* field) {
  DataModelHost::Instance().Dirty(kModel, field);
}

bool UiPerfModel::InjectStylesheet(const std::string& rcss) {
  if (!context_ || context_->GetNumDocuments() == 0) {
    return false;
  }
  return RmlMount::InjectRcss(context_->GetDocument(0), rcss, "ui_perf_test");
}

} // namespace pp::dude::view
