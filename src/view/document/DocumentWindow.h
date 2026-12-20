#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace pp::dude::view {

/** A chunk of a document's blocks ends once it holds this much text or this many blocks (a PDF page is one block). */
inline constexpr size_t kDocumentChunkBytes = 16 * 1024;
inline constexpr size_t kDocumentChunkBlocks = 50;
/** The page draws at most this many chunks at once: a long document never puts more than a few hundred blocks, or
 *  about 64 KiB of text, on the page (projects/in-app-reader, design § Long documents). */
inline constexpr size_t kDocumentWindowChunks = 4;
/** A document opens with this many chunks drawn. */
inline constexpr size_t kDocumentFirstChunks = 2;

/**
 * Pure rule for how much of a long document the document page draws (no RmlUi): its blocks cut into chunks, and a
 * window of chunks that moves as the reader nears either end. Chunks left above are replaced by a space as tall as
 * they were, so what shows does not move; the page measures that height (`space_before`) before they go.
 */
class DocumentWindow {
public:
  /** Cuts a document whose blocks hold `sizes` bytes of text into chunks; the window is back at its first chunks. */
  void Reset(const std::vector<size_t>& sizes);

  /** The drawn blocks: [Begin(), End()). */
  size_t Begin() const { return Start(first_); }
  size_t End() const { return Start(last_); }
  /** The space above the first drawn block, standing for the chunks left above, in the page's pixels. */
  float TopSpace() const { return space_[first_]; }
  bool MoreAbove() const { return first_ > 0; }
  bool MoreBelow() const { return last_ < chunk_starts_.size(); }

  /**
   * Draws one more chunk below. When the window is full its first chunk goes, and `space_before(block)` tells how much
   * space must stand above block `block` (the first one kept) for nothing to move; with no answer (not laid out yet)
   * the chunk stays and the window holds one more for now. True when the window changed.
   */
  bool GrowDown(const std::function<std::optional<float>(size_t block)>& space_before);
  /** Draws the chunk above again, in the place of its space; the last chunk goes when the window is full. */
  bool GrowUp();

private:
  size_t Start(size_t chunk) const { return chunk < chunk_starts_.size() ? chunk_starts_[chunk] : block_count_; }

  std::vector<size_t> chunk_starts_;
  size_t block_count_ = 0;
  size_t first_ = 0;
  size_t last_ = 0;
  /** space_[c]: the space above the window when it starts at chunk c (measured when chunk c - 1 went). */
  std::vector<float> space_ = {0.f};
};

} // namespace pp::dude::view
