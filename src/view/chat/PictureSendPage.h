#pragma once

#include <ui/base/Types.h>

#include <functional>
#include <optional>
#include <vector>

namespace ui {
class Context;
}

namespace pp::dude::view {

/** One cell of the picture preview page's thumbnail strip, as the page binds it. */
struct PictureSendCell {
  int index = 0;
  ui::String thumb_src;
  bool ready = false;
  bool current = false;
  bool too_large = false;
  /** A file (not a picture or a video): no thumbnail; the cell shows its type label and the page a file card. */
  bool is_file = false;
  ui::String name;
  ui::String size_label;
  /** The chat file card's type label ("PDF"); empty: the generic file icon. */
  ui::String ext;
  /** The label's colour family (FileTypeTileKind: "pdf", "zip", ... "other"): the badge's class. */
  ui::String kind = "other";
  /** The thumbnail covering the square cell without stretching: its size and offset in dp, with the unit. */
  ui::String iw = "0dp";
  ui::String ih = "0dp";
  ui::String ml = "0dp";
  ui::String mt = "0dp";
};

/** What the picture preview page (`picture_send`) shows, as it binds it. */
struct PictureSendState {
  ui::String title;
  std::vector<PictureSendCell> cells;
  bool show_strip = false;
  ui::String current_src;
  bool current_ready = false;
  /** The current picture fitted into the stage (the engine has no "contain" fit for an <img>), in dp with the unit. */
  ui::String image_w = "0dp";
  ui::String image_h = "0dp";
  bool current_preparing = false;
  bool current_video = false;
  bool current_too_large = false;
  bool current_is_file = false;
  ui::String current_name;
  ui::String current_size;
  ui::String current_ext;
  ui::String current_kind = "other";
  bool show_original = true;
  bool allow_original = true;
  bool desktop = false;
  ui::String recipient;
  ui::String recipient_prefix;
  ui::String recipient_name;
  ui::String recipient_suffix;
  ui::String recipient_initial;
  bool has_items = false;
  ui::String text;
  bool original = false;
  ui::String size_label;
  ui::String send_label;
  bool can_send = false;
};

/** The page's taps. `press` / `release`: a swipe on the stage, the pointer's x in pixels. */
struct PictureSendActions {
  std::function<void()> back;
  std::function<void()> send;
  std::function<void()> remove;
  std::function<void(int index)> select;
  std::function<void()> toggle_original;
  std::function<void()> play;
  std::function<void(int x)> press;
  std::function<void(int x)> release;
};

/** A size in dp. */
struct SizeDp {
  float width = 0.f;
  float height = 0.f;
};

/** The picture preview page's data model and the room its stage (`ps-stage`) has. UI thread. */
class PictureSendPage {
public:
  /** Binds `state` (it must outlive the page's documents) and `actions` as the `picture_send` model. */
  bool Register(ui::Context* context, PictureSendState& state, PictureSendActions actions);
  bool Registered() const { return context_ != nullptr; }
  /** The page's bound state changed. */
  void Dirty() const;
  /** The stage's content box in dp; nullopt when the page or the stage is not there. */
  std::optional<SizeDp> StageSize() const;
  /** The window's width in dp (0 when not registered). */
  float WindowWidthDp() const;

private:
  ui::Context* context_ = nullptr;
  PictureSendActions actions_;
};

} // namespace pp::dude::view
