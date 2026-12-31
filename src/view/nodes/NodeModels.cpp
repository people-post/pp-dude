#include "view/nodes/NodeModels.h"

#include "view/DataEvent.h"
#include "view/nodes/NodeViewTypes.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

namespace {

/** Calls `f` with `args` when it is set. */
template <typename F, typename... Args>
void Call(const F& f, Args&&... args) {
  if (f) {
    f(std::forward<Args>(args)...);
  }
}

} // namespace

NodesModel::NodesModel(NodesActions actions) : actions_(std::move(actions)) {}

void NodesModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto nodes = ctor.RegisterStruct<NodesShown>()) {
    nodes.RegisterMember("shown", &NodesShown::shown);
    nodes.RegisterMember("mine", &NodesShown::mine);
    nodes.RegisterMember("used", &NodesShown::used);
    nodes.RegisterMember("can_add", &NodesShown::can_add);
    nodes.RegisterMember("badge", &NodesShown::badge);
    nodes.RegisterMember("note", &NodesShown::note);
  }
  ctor.Bind("nodes", &shown_);
  ctor.BindEventCallback("open_node",
                         DataEvent<std::string>([this](const std::string& key) { Call(actions_.open, key); }));
  ctor.BindEventCallback("add_node", DataEvent<>([this] { Call(actions_.add); }));
}

void NodesModel::Show(NodesShown shown) {
  shown_ = std::move(shown);
  DirtyNodeField("nodes");
}

NodePageModel::NodePageModel(NodePageActions actions) : actions_(std::move(actions)) {}

template <typename F>
void NodePageModel::Run(F&& action) {
  if (!busy_) {
    std::forward<F>(action)();
  }
}

void NodePageModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto line = ctor.RegisterStruct<NodeStatusLine>()) {
    line.RegisterMember("line", &NodeStatusLine::line);
    line.RegisterMember("tone", &NodeStatusLine::tone);
  }
  ctor.RegisterArray<std::vector<NodeStatusLine>>();
  if (auto page = ctor.RegisterStruct<NodePageShown>()) {
    page.RegisterMember("role", &NodePageShown::role);
    page.RegisterMember("head", &NodePageShown::head);
    page.RegisterMember("terms", &NodePageShown::terms);
    page.RegisterMember("read_only", &NodePageShown::read_only);
    page.RegisterMember("status", &NodePageShown::status);
    page.RegisterMember("people", &NodePageShown::people);
    page.RegisterMember("can_invite", &NodePageShown::can_invite);
    page.RegisterMember("can_price", &NodePageShown::can_price);
    page.RegisterMember("can_share", &NodePageShown::can_share);
    page.RegisterMember("can_end", &NodePageShown::can_end);
    page.RegisterMember("can_remove", &NodePageShown::can_remove);
    page.RegisterMember("ask_owner", &NodePageShown::ask_owner);
    page.RegisterMember("owner", &NodePageShown::owner);
    page.RegisterMember("you_line", &NodePageShown::you_line);
    page.RegisterMember("you_tone", &NodePageShown::you_tone);
    page.RegisterMember("can_answer", &NodePageShown::can_answer);
    page.RegisterMember("can_pay", &NodePageShown::can_pay);
    page.RegisterMember("can_leave", &NodePageShown::can_leave);
  }
  ctor.Bind("node_page", &shown_);
  ctor.Bind("node_page_busy", &busy_);
  ctor.BindEventCallback("node_message", DataEvent<std::string>([this](const std::string& account) {
                           Run([&] { Call(actions_.message, account); });
                         }));
  ctor.BindEventCallback("node_remove_person", DataEvent<std::string>([this](const std::string& account) {
                           Run([&] { Call(actions_.remove_person, account); });
                         }));
  ctor.BindEventCallback("node_invite", DataEvent<>([this] { Run([&] { Call(actions_.invite); }); }));
  ctor.BindEventCallback("node_change_price", DataEvent<>([this] { Run([&] { Call(actions_.change_price); }); }));
  ctor.BindEventCallback("node_share", DataEvent<>([this] { Run([&] { Call(actions_.share); }); }));
  ctor.BindEventCallback("node_set_end", DataEvent<>([this] { Run([&] { Call(actions_.set_end); }); }));
  ctor.BindEventCallback("node_remove", DataEvent<>([this] { Run([&] { Call(actions_.remove); }); }));
  ctor.BindEventCallback("node_owner_yes", DataEvent<>([this] { Run([&] { Call(actions_.owner_answer, true); }); }));
  ctor.BindEventCallback("node_owner_no", DataEvent<>([this] { Run([&] { Call(actions_.owner_answer, false); }); }));
  ctor.BindEventCallback("node_join", DataEvent<>([this] { Run([&] { Call(actions_.answer, true); }); }));
  ctor.BindEventCallback("node_not_now", DataEvent<>([this] { Run([&] { Call(actions_.answer, false); }); }));
  ctor.BindEventCallback("node_pay", DataEvent<>([this] { Run([&] { Call(actions_.pay); }); }));
  ctor.BindEventCallback("node_leave", DataEvent<>([this] { Run([&] { Call(actions_.leave); }); }));
}

void NodePageModel::Show(NodePageShown shown) {
  shown_ = std::move(shown);
  DirtyNodeField("node_page");
}

void NodePageModel::SetBusy(const bool busy) {
  busy_ = busy;
  DirtyNodeField("node_page_busy");
}

NodeAddModel::NodeAddModel(NodeAddActions actions) : actions_(std::move(actions)) {}

void NodeAddModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto add = ctor.RegisterStruct<NodeAddShown>()) {
    add.RegisterMember("stage", &NodeAddShown::stage);
    add.RegisterMember("draft", &NodeAddShown::draft);
    add.RegisterMember("error", &NodeAddShown::error);
    add.RegisterMember("can_scan", &NodeAddShown::can_scan);
    add.RegisterMember("added", &NodeAddShown::added);
    add.RegisterMember("can_price", &NodeAddShown::can_price);
    add.RegisterMember("can_invite", &NodeAddShown::can_invite);
  }
  ctor.Bind("node_add", &shown_);
  ctor.BindEventCallback("node_add_submit", DataEvent<>([this] {
                           if (shown_.stage == NodeAddStage::Enter && !shown_.draft.empty()) {
                             Call(actions_.submit, std::string(shown_.draft));
                           }
                         }));
  ctor.BindEventCallback("node_add_scan", DataEvent<>([this] {
                           if (shown_.stage == NodeAddStage::Enter && shown_.can_scan) {
                             Call(actions_.scan);
                           }
                         }));
  ctor.BindEventCallback("node_add_mine", DataEvent<>([this] {
                           if (shown_.stage == NodeAddStage::AskOwner) {
                             Call(actions_.mine, true);
                           }
                         }));
  ctor.BindEventCallback("node_add_not_mine", DataEvent<>([this] {
                           if (shown_.stage == NodeAddStage::AskOwner) {
                             Call(actions_.mine, false);
                           }
                         }));
  ctor.BindEventCallback("node_add_price", DataEvent<>([this] { Call(actions_.price); }));
  ctor.BindEventCallback("node_add_invite", DataEvent<>([this] { Call(actions_.invite); }));
}

void NodeAddModel::Show(NodeAddShown shown) {
  shown_ = std::move(shown);
  DirtyNodeField("node_add");
}

NodePriceModel::NodePriceModel(NodePriceActions actions) : actions_(std::move(actions)) {}

void NodePriceModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto price = ctor.RegisterStruct<NodePriceShown>()) {
    price.RegisterMember("title", &NodePriceShown::title);
    price.RegisterMember("now", &NodePriceShown::now);
    price.RegisterMember("price", &NodePriceShown::price);
    price.RegisterMember("network", &NodePriceShown::network);
    price.RegisterMember("account", &NodePriceShown::account);
    price.RegisterMember("networks", &NodePriceShown::networks);
    price.RegisterMember("terms", &NodePriceShown::terms);
    price.RegisterMember("reviewing", &NodePriceShown::reviewing);
    price.RegisterMember("review", &NodePriceShown::review);
    price.RegisterMember("error", &NodePriceShown::error);
    price.RegisterMember("busy", &NodePriceShown::busy);
  }
  ctor.Bind("node_price", &shown_);
  ctor.BindEventCallback("node_price_review", DataEvent<>([this] {
                           if (!shown_.busy && !shown_.reviewing) {
                             Call(actions_.review, NodePriceDraft{.price = std::string(shown_.price),
                                                                  .network = std::string(shown_.network),
                                                                  .account = std::string(shown_.account)});
                           }
                         }));
  ctor.BindEventCallback("node_price_sign", DataEvent<>([this] {
                           if (!shown_.busy && shown_.reviewing) {
                             Call(actions_.sign);
                           }
                         }));
  ctor.BindEventCallback("node_price_edit", DataEvent<>([this] {
                           if (!shown_.busy && shown_.reviewing) {
                             Call(actions_.edit);
                           }
                         }));
}

void NodePriceModel::Show(NodePriceShown shown) {
  shown_ = std::move(shown);
  DirtyNodeField("node_price");
}

NodeEndModel::NodeEndModel(NodeEndActions actions) : actions_(std::move(actions)) {}

void NodeEndModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto end = ctor.RegisterStruct<NodeEndShown>()) {
    end.RegisterMember("title", &NodeEndShown::title);
    end.RegisterMember("now", &NodeEndShown::now);
    end.RegisterMember("choices", &NodeEndShown::choices);
    end.RegisterMember("note", &NodeEndShown::note);
    end.RegisterMember("can_withdraw", &NodeEndShown::can_withdraw);
    end.RegisterMember("error", &NodeEndShown::error);
    end.RegisterMember("busy", &NodeEndShown::busy);
  }
  ctor.Bind("node_end", &shown_);
  ctor.BindEventCallback("node_end_choose", DataEvent<int>([this](const int index) {
                           if (!shown_.busy && index >= 0 && static_cast<size_t>(index) < shown_.choices.size()) {
                             Call(actions_.choose, index);
                           }
                         }));
  ctor.BindEventCallback("node_end_withdraw", DataEvent<>([this] {
                           if (!shown_.busy && shown_.can_withdraw) {
                             Call(actions_.withdraw);
                           }
                         }));
}

void NodeEndModel::Show(NodeEndShown shown) {
  shown_ = std::move(shown);
  DirtyNodeField("node_end");
}

NodeShareModel::NodeShareModel(NodeShareActions actions) : actions_(std::move(actions)) {}

void NodeShareModel::Bind(ui::DataModelConstructor& ctor, ui::Context* context) {
  context_ = context;
  if (auto share = ctor.RegisterStruct<NodeShareShown>()) {
    share.RegisterMember("link", &NodeShareShown::link);
    share.RegisterMember("qr_svg_rml", &NodeShareShown::qr_svg_rml);
    share.RegisterMember("qr_size", &NodeShareShown::qr_size);
    share.RegisterMember("error", &NodeShareShown::error);
    share.RegisterMember("busy", &NodeShareShown::busy);
  }
  ctor.Bind("node_share", &shown_);
  ctor.BindEventCallback("node_share_copy", DataEvent<>([this] {
                           if (!shown_.busy && !shown_.link.empty()) {
                             Call(actions_.copy);
                           }
                         }));
}

void NodeShareModel::Show(NodeShareShown shown) {
  shown_ = std::move(shown);
  DirtyNodeField("node_share");
}

QrDisplay NodeShareModel::QrSide(const bool compact) const {
  return QrDisplayFor(compact, context_);
}

PayPageModel::PayPageModel(PayPageActions actions) : actions_(std::move(actions)) {}

void PayPageModel::Bind(ui::DataModelConstructor& ctor) {
  ctor.Bind("node_pay", &shown_);
  ctor.BindEventCallback("node_pay_copy", DataEvent<>([this] {
                           if (!shown_.request.empty()) {
                             Call(actions_.copy);
                           }
                         }));
  ctor.BindEventCallback("node_pay_open_wallet", DataEvent<>([this] {
                           if (!shown_.request.empty() && shown_.can_open_wallet) {
                             Call(actions_.open_wallet);
                           }
                         }));
}

void PayPageModel::Show(PayRequestView shown) {
  shown_ = std::move(shown);
  DirtyNodeField("node_pay");
}

void NodeModels::Bind(ui::DataModelConstructor& ctor, ui::Context* context) {
  BindNodeViewTypes(ctor);
  nodes.Bind(ctor);
  page.Bind(ctor);
  add.Bind(ctor);
  price.Bind(ctor);
  pay.Bind(ctor);
  end.Bind(ctor);
  share.Bind(ctor, context);
}

} // namespace pp::dude::view
