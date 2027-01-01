#include <acl_api.h>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace {

struct EventRecorder {
  std::vector<std::string> events;
};

void record_event(void* user_data, const char* event_json) {
  auto* recorder = static_cast<EventRecorder*>(user_data);
  recorder->events.emplace_back(event_json == nullptr ? "" : event_json);
}

nlohmann::json parse_result(AclResult result, int32_t expected_code = 0) {
  EXPECT_EQ(result.code, expected_code);
  EXPECT_NE(result.json, nullptr);
  nlohmann::json parsed = nlohmann::json::parse(result.json == nullptr ? "{}" : result.json);
  acl_free_string(result.json);
  return parsed;
}

std::string text(const nlohmann::json& value) {
  return value.get<std::string>();
}

int number(const nlohmann::json& value) {
  return value.get<int>();
}

std::uint64_t sequence(const nlohmann::json& value) {
  return value.get<std::uint64_t>();
}

bool flag(const nlohmann::json& value) {
  return value.get<bool>();
}

TEST(AclCoreTest, AbiVersionIsOne) {
  EXPECT_EQ(acl_abi_version(), 1u);
}

TEST(AclCoreTest, CreateRejectsMissingOrMalformedOptions) {
  EXPECT_EQ(acl_core_create(nullptr), nullptr);
  EXPECT_EQ(acl_core_create(""), nullptr);
  EXPECT_EQ(acl_core_create("{bad"), nullptr);
  EXPECT_EQ(acl_core_create("[]"), nullptr);
}

TEST(AclCoreTest, PingEchoesMessageAndReturnsPong) {
  AclCore* core = acl_core_create("{\"root\":\"/tmp/acl-test-root\"}");
  ASSERT_NE(core, nullptr);
  auto response = parse_result(acl_system_ping(core, "{\"message\":\"hello-acl\"}"));
  EXPECT_TRUE(flag(response["ok"]));
  EXPECT_EQ(number(response["apiVersion"]), 1);
  EXPECT_EQ(text(response["data"]["reply"]), "pong");
  EXPECT_EQ(text(response["data"]["echo"]), "hello-acl");
  EXPECT_EQ(number(response["data"]["abiVersion"]), 1);
  EXPECT_TRUE(response["error"].is_null());
  acl_core_destroy(core);
}

TEST(AclCoreTest, PingDefaultsToEmptyEcho) {
  AclCore* core = acl_core_create("{}");
  ASSERT_NE(core, nullptr);
  auto response = parse_result(acl_system_ping(core, "{}"));
  EXPECT_EQ(text(response["data"]["echo"]), "");
  acl_core_destroy(core);
}

TEST(AclCoreTest, PingRejectsInvalidJsonAndInvalidArguments) {
  AclCore* core = acl_core_create("{}");
  ASSERT_NE(core, nullptr);

  auto malformed = parse_result(acl_system_ping(core, "{bad"), 1002);
  EXPECT_FALSE(flag(malformed["ok"]));
  EXPECT_EQ(text(malformed["error"]["code"]), "INVALID_JSON");

  auto wrong_type = parse_result(acl_system_ping(core, "{\"message\":42}"), 1001);
  EXPECT_EQ(text(wrong_type["error"]["code"]), "INVALID_ARGUMENT");

  auto unknown_key = parse_result(acl_system_ping(core, "{\"message\":\"x\",\"extra\":true}"), 1001);
  EXPECT_EQ(text(unknown_key["error"]["code"]), "INVALID_ARGUMENT");

  const std::string long_payload = "{\"message\":\"" + std::string(257, 'a') + "\"}";
  auto too_long = parse_result(acl_system_ping(core, long_payload.c_str()), 1001);
  EXPECT_EQ(text(too_long["error"]["code"]), "INVALID_ARGUMENT");

  auto no_core = parse_result(acl_system_ping(nullptr, "{}"), 1003);
  EXPECT_EQ(text(no_core["error"]["code"]), "NOT_INITIALIZED");

  acl_core_destroy(core);
}

TEST(AclCoreTest, SystemInfoDescribesPlatformAndRoot) {
  AclCore* core = acl_core_create("{\"root\":\"/tmp/acl-info-root\"}");
  ASSERT_NE(core, nullptr);
  auto response = parse_result(acl_system_info(core, "{}"));
  EXPECT_EQ(text(response["data"]["name"]), "All craft launcher");
  EXPECT_EQ(text(response["data"]["core"]), "acl_core");
  EXPECT_EQ(text(response["data"]["version"]), "0.1.0");
  EXPECT_EQ(number(response["data"]["abiVersion"]), 1);
  EXPECT_EQ(text(response["data"]["root"]), "/tmp/acl-info-root");
#if defined(_WIN32)
  EXPECT_EQ(text(response["data"]["platform"]), "windows");
#elif defined(__APPLE__)
  EXPECT_EQ(text(response["data"]["platform"]), "macos");
#else
  EXPECT_EQ(text(response["data"]["platform"]), "linux");
#endif
  EXPECT_FALSE(text(response["data"]["arch"]).empty());

  auto invalid = parse_result(acl_system_info(core, "{\"unexpected\":1}"), 1001);
  EXPECT_EQ(text(invalid["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

TEST(AclCoreTest, EventSinkReceivesSequencedPongEvents) {
  AclCore* core = acl_core_create("{\"root\":\"/tmp/acl-event-root\"}");
  ASSERT_NE(core, nullptr);
  EventRecorder recorder;
  acl_core_set_event_sink(core, record_event, &recorder);

  parse_result(acl_system_ping(core, "{\"message\":\"one\"}"));
  parse_result(acl_system_ping(core, "{\"message\":\"two\"}"));

  ASSERT_EQ(recorder.events.size(), 2u);
  auto first = nlohmann::json::parse(recorder.events[0]);
  auto second = nlohmann::json::parse(recorder.events[1]);
  EXPECT_EQ(sequence(first["seq"]), 1u);
  EXPECT_EQ(text(first["type"]), "system.pong");
  EXPECT_EQ(text(first["payload"]["echo"]), "one");
  EXPECT_EQ(sequence(second["seq"]), 2u);
  EXPECT_EQ(text(second["payload"]["echo"]), "two");

  acl_core_set_event_sink(core, nullptr, nullptr);
  acl_core_destroy(core);
}

TEST(AclCoreTest, DestroyNullIsSafe) {
  acl_core_destroy(nullptr);
  acl_free_string(nullptr);
  SUCCEED();
}

TEST(AclCoreTest, ClosedNetworkFeaturesReturnNotOpenSource) {
  AclCore* core = acl_core_create("{}");
  ASSERT_NE(core, nullptr);
  auto check_closed = [core](AclResult result) {
    auto parsed = parse_result(result, 1005);
    EXPECT_FALSE(flag(parsed["ok"]));
    EXPECT_EQ(text(parsed["error"]["code"]), "NOT_OPEN_SOURCE");
    EXPECT_EQ(text(parsed["error"]["message"]), "联机服务未开源");
  };
  check_closed(acl_multiplayer_overview(core, "{}"));
  check_closed(acl_lobby_overview(core, "{}"));
  check_closed(acl_terracotta_status(core, "{}"));
  check_closed(acl_friend_overview(core, "{}"));
  check_closed(acl_server_prepare(core, "{}"));
  acl_core_destroy(core);
}

}
