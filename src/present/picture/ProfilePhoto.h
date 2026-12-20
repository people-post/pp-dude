#pragma once

#include "present/AttachmentRead.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Where a profile photo (this account's or a contact's stored icon: a plain local file) is read for the picture
 * viewer. The worker reads and decodes; the UI thread shows.
 */
struct ProfilePhotoPorts {
  std::function<void(std::function<void()>)> post_worker;
  std::function<void(std::function<void()>)> post_ui;
  /** Worker: the file's bytes, at most `limit`; none when it is missing, unreadable or longer. */
  std::function<std::optional<ByteVector>(const std::string& path, uint64_t limit)> read_file;
  /** Worker: the bytes decoded as the viewer shows them (DecodeViewerPicture). */
  std::function<PictureDecodeAnswer(const ByteVector& bytes, const std::string& type_hint)> decode;
};

/**
 * The photo at `path` as the viewer shows it, titled `title` (the person's name, or empty). With no pixels its note
 * says why: too large, or not a picture this build reads (a missing file too). Worker.
 */
ReadPicture ReadProfilePhoto(const std::string& path, std::string title, const ProfilePhotoPorts& ports);

/** A picture's bytes decoded for the viewer: at most kPictureViewerMaxEdge long, kPictureMaxPixels, premultiplied. */
PictureDecodeAnswer DecodeViewerPicture(const ByteVector& bytes, const std::string& type_hint);

/** The file at `path` (UTF-8), when it is at most `limit` bytes long. Any thread. */
std::optional<ByteVector> ReadFileWithin(const std::string& path, uint64_t limit);

} // namespace pp::dude::present
