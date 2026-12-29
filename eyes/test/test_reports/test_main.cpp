#include <unity.h>

#include <climits>
#include <initializer_list>
#include <cmath>
#include <cstring>
#include <limits>

#include "Observation.h"

using igortret::EyesReport;
using igortret::eyes::Axes;
using igortret::eyes::Box;
using igortret::eyes::GazeTarget;
using Kind = EyesReport::Kind;

namespace {
// Exercise the same encoder and decoder that are linked into the two boards, not a mock parser.
EyesReport throughTheWire(const EyesReport& value) {
  char line[48];
  const size_t length = igortret::eyes::encode(value, line, sizeof(line));
  return length ? igortret::readEyesLine(line, length) : EyesReport{};
}

void test_the_camera_and_frame_agree_on_the_heartbeat_and_empty_frame() {
  char line[48];
  TEST_ASSERT_EQUAL_UINT32(7, igortret::eyes::encode({Kind::kHello}, line, sizeof(line)));
  TEST_ASSERT_EQUAL_STRING("H 1*99\n", line);
  TEST_ASSERT_TRUE(throughTheWire({Kind::kHello}).kind == Kind::kHello);
  TEST_ASSERT_EQUAL_UINT32(5, igortret::eyes::encode({Kind::kNobody}, line, sizeof(line)));
  TEST_ASSERT_EQUAL_STRING("N*4E\n", line);
  TEST_ASSERT_TRUE(throughTheWire({Kind::kNobody}).kind == Kind::kNobody);
  const char example[] = "P -0.42 0.10 0.31*22\r\n";
  const EyesReport point = igortret::readEyesLine(example, sizeof(example) - 1);
  TEST_ASSERT_TRUE(point.kind == Kind::kPerson);
  TEST_ASSERT_FLOAT_WITHIN(0.00001f, -0.42f, point.x);
}

void test_pixel_bounds_become_device_coordinates_and_a_fraction_of_the_view() {
  GazeTarget target;
  const Box full{0, 0, 319, 239, 1.0f};
  const auto centered = throughTheWire(target.observe(&full, 1, 320, 240, 100));
  TEST_ASSERT_TRUE(centered.kind == Kind::kPerson);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, centered.x);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, centered.y);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, centered.size);
  const Box upperLeft{-18, -30, 159, 119, 0.91f};
  const auto corner = throughTheWire(target.observe(&upperLeft, 1, 320, 240, 1000));
  TEST_ASSERT_FLOAT_WITHIN(0.00051f, 159.0f / 319.0f - 1.0f, corner.x);
  TEST_ASSERT_FLOAT_WITHIN(0.00051f, 119.0f / 239.0f - 1.0f, corner.y);
  TEST_ASSERT_EQUAL_FLOAT(0.25f, corner.size);
}

void test_the_largest_reliable_visible_face_wins_regardless_of_input_order() {
  const Box a{10, 40, 30, 60, 0.95f};
  const Box b{65, 39, 87, 61, 0.88f};
  const Box lowScore{1, 1, 99, 99, 0.49f};
  const Box offScreen{130, 2, 200, 30, 0.97f};
  const Box alternatives[] = {lowScore, a, b, offScreen};
  const Box reversed[] = {offScreen, b, a, lowScore};
  GazeTarget leftOrder, rightOrder;
  const auto one = throughTheWire(leftOrder.observe(alternatives, 4, 101, 101, 0));
  const auto other = throughTheWire(rightOrder.observe(reversed, 4, 101, 101, 0));
  TEST_ASSERT_TRUE(one.kind == Kind::kPerson && other.kind == Kind::kPerson);
  TEST_ASSERT_EQUAL_FLOAT(0.52f, one.x);
  TEST_ASSERT_EQUAL_FLOAT(one.x, other.x);
  TEST_ASSERT_EQUAL_FLOAT(one.y, other.y);
}

void test_two_near_equal_faces_do_not_make_the_gaze_jump_from_side_to_side() {
  GazeTarget target;
  const Box first{10, 40, 30, 60, 0.9f};
  const Box others[] = {{65, 39, 87, 61, 0.8f}, {14, 40, 34, 60, 0.9f}};
  const auto initial = target.observe(&first, 1, 101, 101, 20);
  const auto next = throughTheWire(target.observe(others, 2, 101, 101, 160));
  TEST_ASSERT_TRUE(initial.x < next.x && next.x < -0.52f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.552f, next.x);
  const auto afterGap = target.observe(others, 2, 101, 101, 160 + GazeTarget::kForgetMs);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.52f, afterGap.x);
}

void test_a_missing_face_is_reported_immediately_even_if_it_was_there_a_frame_ago() {
  GazeTarget target;
  const Box face{5, 20, 20, 40, 0.8f};
  TEST_ASSERT_TRUE(target.observe(&face, 1, 101, 101, 0).kind == Kind::kPerson);
  TEST_ASSERT_TRUE(throughTheWire(target.observe(nullptr, 0, 101, 101, 100)).kind == Kind::kNobody);
  const Box rejected[] = {{87, 10, 55, 35, 0.9f}, {0, 0, 80, 80, std::numeric_limits<float>::quiet_NaN()},
                          {INT_MIN, INT_MIN, -10, -10, 0.9f}, {8, 8, 8, 12, 0.95f}};
  TEST_ASSERT_TRUE(throughTheWire(target.observe(rejected, 4, 101, 101, 300)).kind == Kind::kNobody);
}

void test_camera_faults_are_silent_not_false_empty_room_reports() {
  GazeTarget target;
  const Box face{1, 1, 4, 4, 0.9f};
  char line[48];
  for (const auto invalid : {target.observe(&face, 1, 0, 240, 18), target.observe(&face, 1, 320, 1, 60),
                             target.observe(nullptr, 1, 320, 240, 70), target.observe(&face, 6, 320, 240, 95)}) {
    TEST_ASSERT_TRUE(invalid.kind == Kind::kNothing);
    TEST_ASSERT_EQUAL_UINT32(0, igortret::eyes::encode(invalid, line, sizeof(line)));
  }
}

void test_mounting_reversals_change_only_the_requested_axis() {
  const Box face{20, 30, 80, 68, 0.83f};
  for (bool invertX : {false, true}) {
    for (bool invertY : {false, true}) {
      GazeTarget target;
      const auto v = throughTheWire(target.observe(&face, 1, 201, 201, 0, Axes{invertX, invertY}));
      TEST_ASSERT_TRUE(v.kind == Kind::kPerson);
      TEST_ASSERT_FLOAT_WITHIN(0.001f, invertX ? 0.5f : -0.5f, v.x);
      TEST_ASSERT_FLOAT_WITHIN(0.001f, invertY ? 0.51f : -0.51f, v.y);
      TEST_ASSERT_FLOAT_WITHIN(0.00051f, 61.0f * 39.0f / (201.0f * 201.0f), v.size);
    }
  }
}

void test_time_since_last_face_is_correct_across_the_device_clock_wrap() {
  GazeTarget target;
  const Box faces[] = {{10, 40, 30, 60, 0.98f}, {65, 39, 87, 61, 0.88f}};
  target.observe(faces, 1, 101, 101, UINT32_MAX - 120);
  TEST_ASSERT_TRUE(target.observe(faces, 2, 101, 101, 100).x < 0.0f);
  TEST_ASSERT_TRUE(target.observe(faces, 2, 101, 101, 100 + GazeTarget::kForgetMs).x > 0.0f);
}

void test_only_complete_and_finite_person_reports_are_written() {
  const EyesReport aim{Kind::kPerson, -1, 1, 0.625f};
  char line[48];
  const size_t wanted = igortret::eyes::encode(aim, line, sizeof(line));
  TEST_ASSERT_TRUE(wanted > 0 && wanted < sizeof(line));
  line[0] = '!';
  TEST_ASSERT_EQUAL_UINT32(0, igortret::eyes::encode(aim, line, wanted));
  TEST_ASSERT_EQUAL_CHAR('!', line[0]);
  TEST_ASSERT_EQUAL_UINT32(wanted, igortret::eyes::encode(aim, line, wanted + 1));
  const auto recovered = igortret::readEyesLine(line, wanted);
  TEST_ASSERT_TRUE(recovered.kind == Kind::kPerson);
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, recovered.x);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, recovered.y);
  TEST_ASSERT_EQUAL_FLOAT(aim.size, recovered.size);
  TEST_ASSERT_EQUAL_UINT32(0, igortret::eyes::encode({Kind::kPerson, 0, 2, 0}, line, sizeof(line)));
  TEST_ASSERT_EQUAL_UINT32(0, igortret::eyes::encode({Kind::kPerson, 0, NAN, 0}, line, sizeof(line)));
  TEST_ASSERT_EQUAL_UINT32(0, igortret::eyes::encode(aim, nullptr, 0));
  line[2] = '+';
  TEST_ASSERT_TRUE(igortret::readEyesLine(line, wanted).kind == Kind::kNothing);
}
}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_the_camera_and_frame_agree_on_the_heartbeat_and_empty_frame);
  RUN_TEST(test_pixel_bounds_become_device_coordinates_and_a_fraction_of_the_view);
  RUN_TEST(test_the_largest_reliable_visible_face_wins_regardless_of_input_order);
  RUN_TEST(test_two_near_equal_faces_do_not_make_the_gaze_jump_from_side_to_side);
  RUN_TEST(test_a_missing_face_is_reported_immediately_even_if_it_was_there_a_frame_ago);
  RUN_TEST(test_camera_faults_are_silent_not_false_empty_room_reports);
  RUN_TEST(test_mounting_reversals_change_only_the_requested_axis);
  RUN_TEST(test_time_since_last_face_is_correct_across_the_device_clock_wrap);
  RUN_TEST(test_only_complete_and_finite_person_reports_are_written);
  return UNITY_END();
}
