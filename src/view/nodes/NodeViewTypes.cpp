#include "view/nodes/NodeViewTypes.h"

#include "view/nodes/NodeViews.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <vector>

namespace pp::dude::view {

const char* StatusToneWord(const StatusTone tone) {
  switch (tone) {
    case StatusTone::Ok:
      return "ok";
    case StatusTone::Pending:
      return "pending";
    case StatusTone::Attention:
      return "attention";
    case StatusTone::Problem:
      return "problem";
    case StatusTone::Quiet:
      return "quiet";
  }
  return "quiet";
}

void DirtyNodeField(const char* field) {
  DataModelHost::Instance().Dirty(kNodesDataModel, field);
}

namespace {

const char* RoleWord(const NodeRole role) {
  return role == NodeRole::Friend ? "friend" : "owner";
}

const char* StageWord(const NodeAddStage stage) {
  switch (stage) {
    case NodeAddStage::Enter:
      return "enter";
    case NodeAddStage::Checking:
      return "checking";
    case NodeAddStage::Claiming:
      return "claiming";
    case NodeAddStage::Done:
      return "done";
  }
  return "enter";
}

} // namespace

void BindNodeViewTypes(ui::DataModelConstructor& ctor) {
  // Read only: the markup compares words (`row.tone == 'attention'`) and builds class names (`tone-{{row.tone}}`).
  ctor.RegisterScalar<StatusTone>(
      [](const StatusTone& tone, ui::Variant& out) { out = ui::String(StatusToneWord(tone)); });
  ctor.RegisterScalar<NodeRole>([](const NodeRole& role, ui::Variant& out) { out = ui::String(RoleWord(role)); });
  ctor.RegisterScalar<NodeAddStage>(
      [](const NodeAddStage& stage, ui::Variant& out) { out = ui::String(StageWord(stage)); });
  ctor.RegisterArray<std::vector<ui::String>>();

  if (auto face = ctor.RegisterStruct<NodeFace>()) {
    face.RegisterMember("letter", &NodeFace::letter);
    face.RegisterMember("photo", &NodeFace::photo);
    face.RegisterMember("tone", &NodeFace::tone);
    face.RegisterMember("node_glyph", &NodeFace::node_glyph);
    face.RegisterMember("mark", &NodeFace::mark);
  }
  if (auto row = ctor.RegisterStruct<NodeRow>()) {
    row.RegisterMember("key", &NodeRow::key);
    row.RegisterMember("title", &NodeRow::title);
    row.RegisterMember("line", &NodeRow::line);
    row.RegisterMember("tone", &NodeRow::tone);
    row.RegisterMember("chip", &NodeRow::chip);
    row.RegisterMember("face", &NodeRow::face);
  }
  ctor.RegisterArray<std::vector<NodeRow>>();
  if (auto terms = ctor.RegisterStruct<NodeTerms>()) {
    terms.RegisterMember("price", &NodeTerms::price);
    terms.RegisterMember("mailbox", &NodeTerms::mailbox);
    terms.RegisterMember("store", &NodeTerms::store);
    terms.RegisterMember("grace", &NodeTerms::grace);
    terms.RegisterMember("end", &NodeTerms::end);
    terms.RegisterMember("summary", &NodeTerms::summary);
  }
  if (auto person = ctor.RegisterStruct<NodePerson>()) {
    person.RegisterMember("account", &NodePerson::account);
    person.RegisterMember("name", &NodePerson::name);
    person.RegisterMember("line", &NodePerson::line);
    person.RegisterMember("tone", &NodePerson::tone);
    person.RegisterMember("chip", &NodePerson::chip);
    person.RegisterMember("face", &NodePerson::face);
    person.RegisterMember("can_message", &NodePerson::can_message);
    person.RegisterMember("can_remove", &NodePerson::can_remove);
  }
  ctor.RegisterArray<std::vector<NodePerson>>();
  if (auto pay = ctor.RegisterStruct<PayRequestView>()) {
    pay.RegisterMember("amount", &PayRequestView::amount);
    pay.RegisterMember("for_line", &PayRequestView::for_line);
    pay.RegisterMember("account", &PayRequestView::account);
    pay.RegisterMember("network", &PayRequestView::network);
    pay.RegisterMember("before", &PayRequestView::before);
    pay.RegisterMember("request", &PayRequestView::request);
    pay.RegisterMember("state", &PayRequestView::state);
    pay.RegisterMember("tone", &PayRequestView::tone);
    pay.RegisterMember("can_open_wallet", &PayRequestView::can_open_wallet);
  }
}

} // namespace pp::dude::view
