#pragma once

#include "present/document/PdfObjects.h"

#include <string>
#include <string_view>

namespace pp::dude::present {

/**
 * `data` through one stream filter, appended to `out`: FlateDecode, LZWDecode (with their PNG and TIFF predictors in
 * `params`), ASCII85Decode, ASCIIHexDecode and RunLengthDecode, by their full or short names. Every byte written counts
 * against `budget.decoded_bytes`; a broken or cut stream keeps what came before the break, and a spent budget stops
 * the stream where it is. False for a filter it does not read (pictures' DCT, JPX, CCITT, JBIG2; Crypt) or parameters
 * it cannot follow.
 */
bool PdfDecode(std::string_view filter, const PdfObject& params, std::string_view data, std::string& out,
               PdfBudget& budget);

} // namespace pp::dude::present
