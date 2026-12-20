#pragma once

#include <ui/base/Types.h>

#include <string>
#include <vector>

namespace pp::dude::view {

/**
 * Registers the face `face_index` of the font file at `path` as a fallback face, from memory: the file is read once
 * for the process and kept (the engine does not copy the bytes, so they outlive every face; the CJK collection's
 * faces share one buffer). `family` empty with `weight` 0: the face's own family and weight (a collection face). False
 * when the file could not be read or the face not loaded.
 */
bool LoadFallbackFaceFromFile(const std::string& path, const std::string& family, int weight, int face_index);

/** Registers the font file at `path` as a fallback face, read by the engine itself. False when it failed. */
bool LoadFallbackFaceFile(const std::string& path);

/**
 * The bytes of the font file at `path`, read once for the process and kept (the buffer LoadFallbackFaceFromFile gives
 * the engine): for another renderer given the app's fonts from memory (a document's figures, present/document). Empty
 * when the file could not be read.
 */
const std::vector<ui::byte>& FontFileBytes(const std::string& path);

} // namespace pp::dude::view
