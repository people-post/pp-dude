#include "present/picture/ProfilePhoto.h"

#include "core/base/PathUtf8.h"
#include "platform/PictureDecode.h"
#include "present/document/DocumentBlocks.h"

#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

ReadPicture ReadProfilePhoto(const std::string& path, std::string title, const ProfilePhotoPorts& ports) {
  ReadPicture picture;
  picture.title = std::move(title);
  std::optional<ByteVector> bytes =
      ports.read_file && !path.empty() ? ports.read_file(path, kPictureReadLimitBytes) : std::nullopt;
  // The decoder sniffs the type: a stored icon's file name need not say it.
  PictureDecodeAnswer answer = bytes && ports.decode ? ports.decode(*bytes, "") : PictureDecodeAnswer{};
  if (!answer.pixels) {
    picture.note_key = answer.too_large ? kDocumentTooLargeNote : kDocumentUnreadableNote;
    return picture;
  }
  picture.pixels = std::make_shared<const ReadPicturePixels>(std::move(*answer.pixels));
  return picture;
}

PictureDecodeAnswer DecodeViewerPicture(const ByteVector& bytes, const std::string& type_hint) {
  PictureDecodeResult decoded = DecodePictureBytes(bytes.data(), bytes.size(), type_hint.c_str(), kPictureViewerMaxEdge,
                                                   kPictureMaxPixels, /*premultiply=*/true);
  PictureDecodeAnswer answer;
  answer.too_large = decoded.failure == PictureDecodeFailure::TooLarge;
  if (decoded.picture) {
    answer.pixels = ReadPicturePixels{decoded.picture->width, decoded.picture->height, decoded.picture->full_width,
                                      decoded.picture->full_height, std::move(decoded.picture->rgba)};
  }
  return answer;
}

std::optional<ByteVector> ReadFileWithin(const std::string& path, const uint64_t limit) {
  std::error_code ec;
  const std::filesystem::path at = PathFromUtf8(path);
  const auto size = std::filesystem::file_size(at, ec);
  if (ec || size == 0 || size > limit) {
    return std::nullopt;
  }
  std::ifstream input(at, std::ios::binary);
  if (!input) {
    return std::nullopt;
  }
  // One more byte than the size asks for: a file that grew since is refused, not cut.
  ByteVector bytes(static_cast<size_t>(size) + 1);
  input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  const auto got = static_cast<uint64_t>(input.gcount());
  if (got == 0 || got > size) {
    return std::nullopt;
  }
  bytes.resize(static_cast<size_t>(got));
  return bytes;
}

} // namespace pp::dude::present
