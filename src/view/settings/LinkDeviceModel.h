#pragma once

#include "view/TapAnchor.h"

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What Me → Security → Link a new device lets the user do; its owner implements it. */
struct LinkDeviceActions {
  /** The new device's code by the camera. */
  std::function<void()> scan_offer;
  /** The new device's code from the clipboard. */
  std::function<void()> paste_offer;
  /** "Send…" beside the reply code; the sheet points at `from`. */
  std::function<void(TapRect from)> send_reply;
  /** "Done", and the page opening or closing. */
  std::function<void()> clear_reply;
  /** "Can't scan?" under the reply code (the model has opened the helper lines already). */
  std::function<void()> more;
  /** A tap on the reply code: full screen. */
  std::function<void()> open_qr;
};

/**
 * Me → Security → Link a new device as the settings model shows it: how the code is read (camera, paste), how long a
 * reply stays valid, and the sealed reply as a QR code with the 4 digits the person checked. The reply's text is never
 * bound (B166): its owner keeps it. UI thread.
 */
class LinkDeviceModel {
public:
  explicit LinkDeviceModel(LinkDeviceActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  /** The page's lines: the validity label, whether "Scan" shows and whether "Send…" does. */
  void SetPage(const std::string& valid_label, bool can_scan, bool can_share);
  void SetCanScan(bool can_scan);
  /** The sealed reply on the page: its QR code (SVG content) at `qr_side` (CSS), and the checked digits. */
  void ShowReply(const std::string& qr_rml, const std::string& qr_side, const std::string& code);
  /** The reply leaves the page ("Can't scan?" folds again). */
  void ClearReply();
  bool reply_shown() const { return reply_shown_; }
  const std::string& reply_qr() const { return reply_qr_rml_; }
  const std::string& reply_code() const { return reply_code_; }
  bool can_scan() const { return can_scan_; }

private:
  void SetMore(bool more);

  LinkDeviceActions actions_;
  bool reply_shown_ = false;
  bool can_scan_ = false;
  bool can_share_ = false;
  std::string reply_qr_rml_;
  std::string qr_side_ = "280dp";
  std::string reply_code_;
  bool reply_more_ = false;
  std::string valid_label_;
};

} // namespace pp::dude::view
