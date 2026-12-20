#include "view/document/DocumentWindow.h"

#include <algorithm>

namespace pp::dude::view {

void DocumentWindow::Reset(const std::vector<size_t>& sizes) {
  chunk_starts_.clear();
  block_count_ = sizes.size();
  size_t bytes = 0;
  size_t blocks = 0;
  for (size_t i = 0; i < sizes.size(); ++i) {
    if (blocks == 0) {
      chunk_starts_.push_back(i);
    }
    bytes += sizes[i];
    ++blocks;
    if (bytes >= kDocumentChunkBytes || blocks >= kDocumentChunkBlocks) {
      bytes = 0;
      blocks = 0;
    }
  }
  first_ = 0;
  last_ = std::min(kDocumentFirstChunks, chunk_starts_.size());
  space_.assign(chunk_starts_.size() + 1, 0.f);
}

bool DocumentWindow::GrowDown(const std::function<std::optional<float>(size_t block)>& space_before) {
  if (!MoreBelow()) {
    return false;
  }
  ++last_;
  // Chunks drawn: the window may have grown past full when a measure failed; it shrinks back one chunk at a time.
  if (last_ - first_ > kDocumentWindowChunks && space_before) {
    if (const std::optional<float> space = space_before(Start(first_ + 1))) {
      space_[first_ + 1] = std::max(*space, 0.f);
      ++first_;
    }
  }
  return true;
}

bool DocumentWindow::GrowUp() {
  if (!MoreAbove()) {
    return false;
  }
  --first_;
  while (last_ - first_ > kDocumentWindowChunks) {
    --last_;
  }
  return true;
}

} // namespace pp::dude::view
