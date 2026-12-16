#pragma once

#include "ai/IToolProvider.h"
#include "config/Config.h"
#include "ai/types/Names.h"

namespace pp::dude::ai {

class WebSearchProvider : public IToolProvider {
public:
  explicit WebSearchProvider(SearchConfig config);

  std::string Id() const override;
  std::vector<ToolDescriptor> ListTools() override;

private:
  SearchConfig config_;
};

} // namespace pp::dude::ai
