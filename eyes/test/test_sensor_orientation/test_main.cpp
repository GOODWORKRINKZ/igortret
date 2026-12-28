#include <unity.h>

#include "SensorOrientation.h"

namespace {
using namespace igortret::eyes;

// Same setter signatures as the camera driver. Record register requests, not image pixels.
struct TestSensor {
  struct {
    uint16_t PID;
  } id;
  explicit TestSensor(uint16_t pid) : id{pid} {}
  int mirror = -1;
  int flip = -1;
  int writes = 0;
  int mirrorError = 0;
  int flipError = 0;

  int (*set_hmirror)(TestSensor*, int) = [](TestSensor* s, int enabled) {
    s->mirror = enabled;
    ++s->writes;
    return s->mirrorError;
  };
  int (*set_vflip)(TestSensor*, int) = [](TestSensor* s, int enabled) {
    s->flip = enabled;
    ++s->writes;
    return s->flipError;
  };
};

void test_the_installed_ov3660_uses_the_orientation_that_made_text_upright() {
  TestSensor sensor(kOV3660);
  TEST_ASSERT_TRUE(orientForDetection(sensor, Mount::kIgortretOV3660) == OrientationResult::kReady);
  TEST_ASSERT_EQUAL_INT(0, sensor.mirror);
  TEST_ASSERT_EQUAL_INT(1, sensor.flip);
  TEST_ASSERT_EQUAL_INT(2, sensor.writes);
}

void test_the_reference_profile_retains_its_own_settings_even_for_the_same_pid() {
  struct Case {
    uint16_t pid;
    int mirror;
    int flip;
  };
  const Case cases[] = {{kOV3660, 1, 0}, {kOV2640, 1, 1}, {kGC0308, 0, 0}, {kGC2145, 0, 0}, {0x1234, 1, 0}};
  for (const auto& c : cases) {
    TestSensor sensor(c.pid);
    TEST_ASSERT_TRUE(orientForDetection(sensor, Mount::kFreenoveReference) == OrientationResult::kReady);
    TEST_ASSERT_EQUAL_INT(c.mirror, sensor.mirror);
    TEST_ASSERT_EQUAL_INT(c.flip, sensor.flip);
    TEST_ASSERT_EQUAL_INT(2, sensor.writes);
  }
}

void test_the_installed_profile_does_not_set_orientation_on_an_unexpected_sensor() {
  TestSensor sensor(kOV2640);
  TEST_ASSERT_TRUE(orientForDetection(sensor, Mount::kIgortretOV3660) == OrientationResult::kWrongSensor);
  TEST_ASSERT_EQUAL_INT(0, sensor.writes);
}

void test_both_register_setters_are_required_before_writing_either_one() {
  TestSensor missingMirror(kOV3660);
  missingMirror.set_hmirror = nullptr;
  TEST_ASSERT_TRUE(orientForDetection(missingMirror, Mount::kIgortretOV3660) == OrientationResult::kDriverError);
  TEST_ASSERT_EQUAL_INT(0, missingMirror.writes);

  TestSensor missingFlip(kOV3660);
  missingFlip.set_vflip = nullptr;
  TEST_ASSERT_TRUE(orientForDetection(missingFlip, Mount::kIgortretOV3660) == OrientationResult::kDriverError);
  TEST_ASSERT_EQUAL_INT(0, missingFlip.writes);
}

void test_a_failed_register_write_does_not_report_a_ready_camera() {
  TestSensor first(kOV3660);
  first.mirrorError = -1;
  TEST_ASSERT_TRUE(orientForDetection(first, Mount::kIgortretOV3660) == OrientationResult::kDriverError);
  TEST_ASSERT_EQUAL_INT(1, first.writes);
  TEST_ASSERT_EQUAL_INT(-1, first.flip);

  TestSensor second(kOV3660);
  second.flipError = -1;
  TEST_ASSERT_TRUE(orientForDetection(second, Mount::kIgortretOV3660) == OrientationResult::kDriverError);
  TEST_ASSERT_EQUAL_INT(2, second.writes);
}
}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_the_installed_ov3660_uses_the_orientation_that_made_text_upright);
  RUN_TEST(test_the_reference_profile_retains_its_own_settings_even_for_the_same_pid);
  RUN_TEST(test_the_installed_profile_does_not_set_orientation_on_an_unexpected_sensor);
  RUN_TEST(test_both_register_setters_are_required_before_writing_either_one);
  RUN_TEST(test_a_failed_register_write_does_not_report_a_ready_camera);
  return UNITY_END();
}
