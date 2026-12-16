#include "ai/tools/WebSearchProvider.h"

#include "ai/tools/WebSearchTool.h"
#include "ai/types/Names.h"

namespace pp::dude::ai {

WebSearchProvider::WebSearchProvider(SearchConfig config) : config_(std::move(config)) {}

std::string WebSearchProvider::Id() const {
  return "web_search";
}

std::vector<ToolDescriptor> WebSearchProvider::ListTools() {
  ToolDescriptor tool = WebSearchTool::Make(config_);
  tool.meta.provider = Id();
  tool.meta.domain = "knowledge";
  tool.meta.risk = "read";
  tool.meta.mutating = false;
  return {std::move(tool)};
}

} // namespace pp::dude::ai
