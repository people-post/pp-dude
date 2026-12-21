#pragma once

#include "view/types/StatusTone.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** The settings model's data model name: the Nodes section and the node pages pushed over it bind into it. */
inline constexpr const char* kNodesDataModel = "settings";

/**
 * Registers the node screens' shared types (NodeViews.h) in the settings model, once: StatusTone, NodeRole and
 * NodeAddStage as words (`ok`, `owner`, `enter`…), NodeFace, NodeRow, NodeTerms, NodePerson, PayRequestView and their
 * lists. The partials (`node_row`, `node_person`, `node_terms`) read them under an alias. NodeModels::Bind calls it
 * before the models bind their fields.
 */
void BindNodeViewTypes(ui::DataModelConstructor& ctor);

/** Marks `field` of the settings model changed: a node model's Show and SetBusy. */
void DirtyNodeField(const char* field);

/** `ok`, `pending`, `attention`, `problem`, `quiet`: the `tone-*` RCSS family's suffix. */
const char* StatusToneWord(StatusTone tone);

} // namespace pp::dude::view
