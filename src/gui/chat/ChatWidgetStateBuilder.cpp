#include "gui/chat/ChatWidgetStateBuilder.h"

#include "common/PbrCompat.h"

namespace pbr {

void ApplyWidgetInits(const std::vector<WidgetInit>& inits, TurnWidgetState& state) {
  for (const WidgetInit& init : inits) {
    if (init.kind == WidgetInitKind::Form) {
      state.has_form = true;
      state.form = BuildFormWidgetState(init.config);
    } else if (init.kind == WidgetInitKind::Calendar) {
      state.has_calendar = true;
      state.calendar = BuildCalendarWidgetState(init.config);
    }
  }
}

} // namespace pbr
