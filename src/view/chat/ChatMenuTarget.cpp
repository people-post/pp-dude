#include "view/chat/ChatMenuTarget.h"

#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/Event.h>
#include <ui/dom/SelectionController.h>

namespace pp::dude::view {

namespace {

/** The element's nearest ancestor carrying `attribute`, or empty. */
std::string FindAttributeUp(ui::Element* element, const char* attribute) {
  for (ui::Element* cur = element; cur; cur = cur->GetParentNode()) {
    if (cur->HasAttribute(attribute)) {
      const ui::String value = cur->GetAttribute(attribute, ui::String());
      return std::string(value.c_str());
    }
  }
  return {};
}

} // namespace

ChatMenuTarget ReadChatMenuTarget(const ContextMenuRequest& request) {
  ChatMenuTarget target;
  target.session_id = FindAttributeUp(request.target, "session-id");
  // The nearest of such an item and a message row wins.
  for (ui::Element* cur = request.target; cur && !cur->HasAttribute("message-id"); cur = cur->GetParentNode()) {
    if (cur->HasAttribute("share-text")) {
      target.shared = ChatMenuSharedItem{cur->GetAttribute("share-text", ui::String()).c_str(),
                                         cur->GetAttribute("share-url", ui::String()).c_str()};
      break;
    }
  }
  target.message_id = FindAttributeUp(request.target, "message-id");
  if (request.context) {
    if (ui::SelectionController* selection = request.context->GetSelectionController()) {
      target.selected_text = selection->GetSelectedText();
    }
  }
  return target;
}

std::optional<ContextMenuRequest> MessageBarRequest(ui::Event& ev) {
  ui::Element* button = ev.GetCurrentElement();
  if (!button) {
    return std::nullopt;
  }
  ContextMenuRequest request;
  request.target = button; // inside the message row: its message-id is found upwards
  request.context = button->GetContext();
  request.position = MenuPositionBelowRightAlignedEvent(ev);
  return request;
}

} // namespace pp::dude::view
