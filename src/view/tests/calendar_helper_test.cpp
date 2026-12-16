#include "view/CalendarHelper.h"

#include <gtest/gtest.h>

#include <string>
#include "view/types/Names.h"

TEST(CalendarHelperTest, TodayLocalDateIsValid) {
  const pp::dude::view::TodayYmd today = pp::dude::view::TodayLocalDate();
  EXPECT_GE(today.month, 1);
  EXPECT_LE(today.month, 12);
  EXPECT_GE(today.day, 1);
  EXPECT_LE(today.day, 31);
}

TEST(CalendarHelperTest, BuildsJune2026Calendar) {
  pp::dude::view::CalendarConfig config;
  config.month = 6;
  config.year = 2026;
  config.min_date = "2026-06-01";
  config.max_date = "2026-06-30";
  config.available_days = {"2026-06-15", "2026-06-16"};

  pp::dude::view::CalendarWidgetState state = pp::dude::view::BuildCalendarState(config);
  ASSERT_FALSE(state.weeks.empty());
  EXPECT_NE(std::string(state.month_label.c_str()).find("June"), std::string::npos);

  int available_count = 0;
  int cell_count = 0;
  for (const pp::dude::view::CalendarWeekRow& week : state.weeks) {
    EXPECT_EQ(week.days.size(), 7u);
    cell_count += static_cast<int>(week.days.size());
    for (const pp::dude::view::CalendarDayRow& day : week.days) {
      if (day.available) {
        ++available_count;
        const std::string iso(day.iso_date.c_str());
        EXPECT_TRUE(iso == "2026-06-15" || iso == "2026-06-16");
      }
    }
  }
  EXPECT_GE(cell_count, 35);
  EXPECT_EQ(available_count, 2);
}

TEST(CalendarHelperTest, ShiftsMonth) {
  pp::dude::view::CalendarConfig config;
  config.month = 6;
  config.year = 2026;
  pp::dude::view::CalendarWidgetState state = pp::dude::view::BuildCalendarState(config);

  pp::dude::view::ShiftCalendarMonth(state, 1);
  EXPECT_EQ(state.month, 7);
  EXPECT_EQ(state.year, 2026);
}

TEST(CalendarHelperTest, TodayConfigAndMockJson) {
  const pp::dude::view::TodayYmd today = pp::dude::view::TodayLocalDate();
  const pp::dude::view::CalendarConfig today_config = pp::dude::view::TodayCalendarConfig();
  EXPECT_EQ(today_config.month, today.month);
  EXPECT_EQ(today_config.year, today.year);

  const pp::dude::view::CalendarWidgetState today_state = pp::dude::view::BuildCalendarState(today_config);
  EXPECT_EQ(today_state.month, today.month);
  EXPECT_EQ(today_state.year, today.year);

  const std::string mock_json = pp::dude::view::MockCalendarReplyJson();
  EXPECT_NE(mock_json.find("calendar"), std::string::npos);
  EXPECT_NE(mock_json.find(std::to_string(today.year)), std::string::npos);
}
