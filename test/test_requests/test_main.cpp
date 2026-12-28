#include <string.h>
#include <unity.h>

#include <string>

#include "EyesProtocol.h"
#include "FaceRequest.h"

using namespace igortret;

namespace {

bool read(const char* body, FaceRequest& request, const MirrorSettings& now = MirrorSettings{}) {
  std::string problem;
  const bool understood = readFaceRequest(body, now, request, problem);
  TEST_ASSERT_EQUAL_INT(understood ? 1 : 0, problem.empty() ? 1 : 0);
  return understood;
}

void test_a_request_may_ask_for_several_things() {
  FaceRequest request;
  TEST_ASSERT_TRUE(read(R"({"mood": "happy", "for": 2.5, "look": [-0.5, 0.25], "say": 0.4, "show": true})", request));
  TEST_ASSERT_TRUE(request.hasCue && request.cue.hasLook && request.hasLoudness && request.hasShow && request.show);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(face::Mood::kHappy), static_cast<int>(request.cue.mood));
  TEST_ASSERT_EQUAL_UINT32(2500, request.moodForMs);
  TEST_ASSERT_EQUAL_FLOAT(-0.5f, request.cue.look.x);
  TEST_ASSERT_EQUAL_FLOAT(0.25f, request.cue.look.y);
  TEST_ASSERT_FALSE(request.hasSettings);
  TEST_ASSERT_FALSE(request.leave);
}

void test_a_mood_without_a_time_lasts() {
  FaceRequest request;
  TEST_ASSERT_TRUE(read(R"({"mood": "asleep"})", request));
  TEST_ASSERT_EQUAL_UINT32(0, request.moodForMs);
}

void test_settings_change_only_what_is_named() {
  MirrorSettings now;
  now.stays = true;
  now.backAfterSeconds = 45;
  now.panels.quarterTurns = 1;
  now.panels.lowerIsTurned = true;
  now.link.otherEdge = true;
  FaceRequest request;
  TEST_ASSERT_TRUE(read(R"({"who": "boy", "panels": {"upperIsTurned": true, "clockKhz": 5000}})", request, now));
  TEST_ASSERT_TRUE(request.hasSettings);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Who::kBoy), static_cast<int>(request.settings.who));
  TEST_ASSERT_TRUE(request.settings.stays);
  TEST_ASSERT_EQUAL_UINT16(45, request.settings.backAfterSeconds);
  TEST_ASSERT_EQUAL_UINT8(1, request.settings.panels.quarterTurns);
  TEST_ASSERT_TRUE(request.settings.panels.upperIsTurned);
  TEST_ASSERT_TRUE(request.settings.panels.lowerIsTurned);
  TEST_ASSERT_EQUAL_UINT16(5000, request.settings.link.clockKhz);
  TEST_ASSERT_TRUE(request.settings.link.otherEdge);
  TEST_ASSERT_EQUAL_UINT8(2, request.settings.link.blanking);
}

void test_the_check_of_the_panels_is_asked_for_and_ended() {
  FaceRequest request;
  TEST_ASSERT_TRUE(read("{}", request));
  TEST_ASSERT_FALSE(request.hasCheck);
  TEST_ASSERT_TRUE(read(R"({"check": true})", request));
  TEST_ASSERT_TRUE(request.hasCheck && request.check && !request.hasSettings);
  TEST_ASSERT_TRUE(request.checkWay == FaceRequest::kEveryWay);
  TEST_ASSERT_TRUE(read(R"({"check": 3})", request));
  TEST_ASSERT_TRUE(request.check && request.checkWay == 3);
  TEST_ASSERT_TRUE(read(R"({"check": 0})", request));
  TEST_ASSERT_TRUE(request.check && request.checkWay == 0);
  TEST_ASSERT_TRUE(read(R"({"check": false})", request));
  TEST_ASSERT_TRUE(request.hasCheck && !request.check);
}

void test_what_makes_no_sense_is_refused() {
  FaceRequest request;
  for (const char* body : {"", "hello", "[1]", R"({"mood": "furious"})", R"({"mood": "happy", "for": -1})",
                           R"({"mood": "happy", "for": "long"})", R"({"look": [1]})", R"({"look": "left"})",
                           R"({"who": "girl"})", R"({"backAfter": -5})", R"({"panels": {"turns": 4}})",
                           R"({"panels": {"clockKhz": 500}})", R"({"panels": {"blanking": 0}})",
                           R"({"panels": {"drive": 4}})", R"({"check": 99})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
}

void test_the_status_names_everything() {
  FaceStatus status;
  status.onScreen = true;
  status.mood = face::Mood::kWinking;
  status.milliamps = 1234;
  status.framesPerSecond = 41;
  const std::string json = writeFaceStatus(status);
  for (const char* field : {R"("who":"mask")", R"("mood":"winking")", R"("onScreen":true)", R"("eyes":false)",
                            R"("milliamps":1234)", R"("fps":41)", R"("backAfter":180)", R"("turns":2)",
                            R"("lowerIsTurned":false)", R"("clockKhz":10000)", R"("otherEdge":true)",
                            R"("showing":"face")", R"("left":0)", R"("width":64)", R"("textFits":[[6,3],[8,4],[10,6]])",
                            R"("moods":["calm",)"}) {
    TEST_ASSERT_TRUE_MESSAGE(json.find(field) != std::string::npos, field);
  }
}

void test_loudness_is_a_plain_word_and_a_number() {
  float loudness = 0.0f;
  TEST_ASSERT_TRUE(readLoudness("say 0.42", 8, loudness));
  TEST_ASSERT_EQUAL_FLOAT(0.42f, loudness);
  TEST_ASSERT_TRUE(readLoudness("say 1\n", 6, loudness));
  for (const char* text : {"say ", "say", "say 1.5", "say -0.1", "say loud", "tell 0.5", "say 0.123456789012"}) {
    TEST_ASSERT_FALSE_MESSAGE(readLoudness(text, strlen(text), loudness), text);
  }
}

void test_the_camera_is_understood() {
  char line[48];
  size_t length = writeEyesLine("P -0.42 0.10 0.31", line, sizeof(line));
  TEST_ASSERT_TRUE(length > 0 && line[length - 1] == '\n');
  const EyesReport person = readEyesLine(line, length);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(EyesReport::Kind::kPerson), static_cast<int>(person.kind));
  TEST_ASSERT_EQUAL_FLOAT(-0.42f, person.x);
  TEST_ASSERT_EQUAL_FLOAT(0.10f, person.y);
  TEST_ASSERT_EQUAL_FLOAT(0.31f, person.size);

  length = writeEyesLine("N", line, sizeof(line));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(EyesReport::Kind::kNobody), static_cast<int>(readEyesLine(line, length).kind));
  length = writeEyesLine("H 1", line, sizeof(line));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(EyesReport::Kind::kHello), static_cast<int>(readEyesLine(line, length).kind));
  TEST_ASSERT_EQUAL_UINT32(0, writeEyesLine("P -0.42 0.10 0.31", line, 10));
}

void test_noise_on_the_wire_is_not_a_person() {
  char line[48];
  const size_t length = writeEyesLine("P 0.50 0.10 0.31", line, sizeof(line));
  for (size_t i = 0; i + 1 < length; ++i) {
    char broken[48];
    memcpy(broken, line, length);
    broken[i] = static_cast<char>(broken[i] ^ 0x04);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(EyesReport::Kind::kNothing), static_cast<int>(readEyesLine(broken, length).kind));
  }
  char far[48];
  const size_t farLength = writeEyesLine("P 1.50 0.10 0.31", far, sizeof(far));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(EyesReport::Kind::kNothing), static_cast<int>(readEyesLine(far, farLength).kind));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(EyesReport::Kind::kNothing), static_cast<int>(readEyesLine("", 0).kind));
}

void test_a_full_twelve_step_performance_and_a_cancel_are_understood() {
  const std::string cue = R"({"mood":"happy","look":[-1,0.8],"at":[0.6,-0.4],"size":0.55,"gesture":"peek","over":1.125,"hold":0})";
  std::string body = R"({"show":true,"acts":[)";
  for (int i = 0; i < 12; ++i) body += (i ? "," : "") + cue;
  FaceRequest request;
  TEST_ASSERT_TRUE(read((body + "]}").c_str(), request));
  TEST_ASSERT_TRUE(request.hasScore && !request.hasCue && request.hasShow);
  TEST_ASSERT_EQUAL_INT(12, request.score.count);
  const auto& last = request.score.acts[11];
  TEST_ASSERT_TRUE(last.hasAt && last.hasLook && last.gesture == face::Gesture::kPeek && last.mood == face::Mood::kHappy);
  TEST_ASSERT_EQUAL_FLOAT(0.55f, last.size);
  TEST_ASSERT_EQUAL_UINT32(1125, last.overMs);
  TEST_ASSERT_EQUAL_UINT32(0, last.holdMs);
  TEST_ASSERT_FALSE(read((body + "," + cue + "]}").c_str(), request));
  TEST_ASSERT_TRUE(read(R"({"acts":[]})", request));
  TEST_ASSERT_TRUE(request.hasScore && request.score.count == 0);
}

void test_invalid_cues_report_the_field_and_do_not_accept_the_score() {
  FaceRequest request;
  for (const char* body : {R"({"acts":[{}]})", R"({"acts":[{"hold":1}]})", R"({"acts":true})",
                           R"({"acts":[],"mood":"happy"})", R"({"acts":[],"show":false})", R"({"acts":[3]})",
                           R"({"at":[0,2]})", R"({"look":[-1.01,0]})", R"({"at":[false,1]})", R"({"at":[0,null]})",
                           R"({"gesture":"fly"})", R"({"size":0.4})", R"({"size":"1.1"})", R"({"size":1.61})",
                           R"({"acts":[{"gesture":"nod","hold":11}]})", R"({"size":1,"over":0})", R"({"say":2})",
                           R"({"show":"yes"})", R"({"at":null})", R"({"panels":{"colour":3}})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
  std::string problem;
  TEST_ASSERT_FALSE(readFaceRequest(R"({"acts":[{"mood":"happy"},{"mvoe":"nod"}]})", {}, request, problem));
  TEST_ASSERT_TRUE(problem.find("acts[1]") != std::string::npos && problem.find("mvoe") != std::string::npos);
  TEST_ASSERT_FALSE(readFaceRequest(R"({"say\"what":0})", {}, request, problem));
  TEST_ASSERT_TRUE(faceError(problem).find(R"(say\"what)") != std::string::npos);
}

void test_the_wardrobe_is_explicit_and_transient() {
  FaceRequest request;
  TEST_ASSERT_TRUE(read(R"({"morph":"boy","over":2.5,"wear":["glasses","hat","bowtie"]})", request));
  TEST_ASSERT_FALSE(request.hasSettings || request.hasWho);
  TEST_ASSERT_TRUE(request.hasCue && request.cue.morph == 1 && request.cue.hasWear && request.needsMorph());
  TEST_ASSERT_EQUAL_UINT8(face::kHat | face::kBowtie | face::kGlasses, request.cue.wear);
  TEST_ASSERT_TRUE(read(R"({"acts":[{"wear":["crown"]},{"morph":"mask","wear":[]}]})", request));
  TEST_ASSERT_EQUAL_INT(0, request.score.acts[1].morph);
  TEST_ASSERT_TRUE(request.score.acts[1].hasWear && request.score.acts[1].wear == 0);
  for (const char* body : {R"({"wear":"hat"})", R"({"morph":"unknown"})", R"({"wear":["cape"]})",
                           R"({"wear":["hat","hat"]})", R"({"wear":["crown","hat"]})", R"({"wear":[null]})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
  FaceStatus status;
  status.mix = 0.5f;
  status.targetBoy = true;
  status.wear = face::kCrown | face::kGlasses;
  const auto body = writeFaceStatus(status);
  TEST_ASSERT_TRUE(body.find(R"("mix":0.500,"morph":"boy","wear":["crown","glasses"])" ) != std::string::npos);
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_a_request_may_ask_for_several_things);
  RUN_TEST(test_a_mood_without_a_time_lasts);
  RUN_TEST(test_settings_change_only_what_is_named);
  RUN_TEST(test_the_check_of_the_panels_is_asked_for_and_ended);
  RUN_TEST(test_what_makes_no_sense_is_refused);
  RUN_TEST(test_the_status_names_everything);
  RUN_TEST(test_loudness_is_a_plain_word_and_a_number);
  RUN_TEST(test_the_camera_is_understood);
  RUN_TEST(test_noise_on_the_wire_is_not_a_person);
  RUN_TEST(test_a_full_twelve_step_performance_and_a_cancel_are_understood);
  RUN_TEST(test_invalid_cues_report_the_field_and_do_not_accept_the_score);
  RUN_TEST(test_the_wardrobe_is_explicit_and_transient);
  return UNITY_END();
}
