#include "view/chat/GroupLinkModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>

namespace pp::dude::view {

namespace {
constexpr const char* kModel = "group_link";
} // namespace

bool GroupLinkModel::Register(ui::Context* context) {
  context_ = context;
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("loading", &view_.loading);
    ctor.Bind("text", &view_.text);
    ctor.Bind("qr_svg_rml", &view_.qr_svg_rml);
    ctor.Bind("qr_size", &view_.qr_size);
    ctor.Bind("expiry", &view_.expiry);
    ctor.Bind("error", &view_.error);
    ctor.Bind("can_revoke", &view_.can_revoke);
    ctor.BindEventCallback("group_link_copy", DataEvent([this] {
                             if (actions_.copy) {
                               actions_.copy();
                             }
                           }));
    ctor.BindEventCallback("group_link_revoke", DataEvent([this] {
                             if (actions_.revoke) {
                               actions_.revoke();
                             }
                           }));
  });
}

void GroupLinkModel::Dirty() {
  if (context_) {
    DataModelHost::Instance().DirtyAll(kModel);
  }
}

QrDisplay GroupLinkModel::QrSide(const bool compact) const {
  return QrDisplayFor(compact, context_);
}

} // namespace pp::dude::view
