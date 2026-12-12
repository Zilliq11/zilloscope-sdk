// Native tests of the web channel's protocol (components/zilloscope_web/protocol.h): HELLO, PING, errors, request
// numbers, the dispatch to the features, the byte reader and writer, the HTTP fallback's framing, /zilloscope/info;
// the messages it shares with the page and the relay, against tests/web-channel/vectors.txt (its argument).
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "../components/zilloscope_web/protocol.h"
#include "web_vectors.h"

using zilloscope::ErrorCode;
using zilloscope::kWebProtocolVersion;
using zilloscope::MessageType;
using zilloscope::WebApi;
using zilloscope::WebClient;
using zilloscope::WebRequest;

namespace {

int g_failures = 0;
// The shared messages (main sets it), for the tests that also write one
const zilloscope_test::WebVectors *g_vectors = nullptr;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

using Bytes = std::vector<uint8_t>;

// An API whose sent messages are kept, with their client.
struct Bench {
  WebApi api{35, 25};
  std::vector<std::pair<WebClient, Bytes>> sent;
  std::vector<WebClient> excepts;
  Bench() {
    api.set_sender([this](WebClient client, WebClient except, Bytes &&message) {
      sent.push_back({client, std::move(message)});
      excepts.push_back(except);
    });
  }
  void handle(WebClient client, const Bytes &message) {
    sent.clear();
    api.handle(client, message.data(), message.size());
  }
  bool error_is(ErrorCode code, uint8_t type, uint8_t request = 0) const {
    return sent.size() == 1 && sent[0].second == Bytes{kWebProtocolVersion, uint8_t(MessageType::ERROR), request,
                                                       uint8_t(code), type};
  }
};

WebApi::Handler accept_all() {
  return [](const WebRequest &, const uint8_t *, size_t) { return ErrorCode::NONE; };
}

void test_hello() {
  Bench b;
  b.api.add_feature("paint", 16, 19, accept_all());
  b.api.greet(7);
  Bytes expected = {kWebProtocolVersion, uint8_t(MessageType::HELLO), 0, 35, 0, 25, 0, 1,
                    5, 'p', 'a', 'i', 'n', 't', 16, 19};
  check(b.sent.size() == 1 && b.sent[0].first == 7 && b.sent[0].second == expected, "hello: size and features");
  b.handle(3, {kWebProtocolVersion, uint8_t(MessageType::HELLO_REQUEST), 9});
  expected[2] = 9;
  check(b.sent.size() == 1 && b.sent[0].first == 3 && b.sent[0].second == expected,
        "hello: on request, with its number");
}

void test_ping() {
  Bench b;
  b.handle(4, {kWebProtocolVersion, uint8_t(MessageType::PING), 0, 1, 2, 3, 4});
  check(b.sent.size() == 1 && b.sent[0].first == 4 &&
            b.sent[0].second == Bytes{kWebProtocolVersion, uint8_t(MessageType::PONG), 0, 1, 2, 3, 4},
        "ping: pong with the token, to the sender");
  b.handle(4, {kWebProtocolVersion, uint8_t(MessageType::PING), 77, 1, 2});
  check(b.error_is(ErrorCode::TRUNCATED, uint8_t(MessageType::PING), 77), "ping: short token refused, its number back");
}

void test_errors() {
  Bench b;
  b.handle(1, {});
  check(b.error_is(ErrorCode::TRUNCATED, 0), "error: empty");
  b.handle(1, {kWebProtocolVersion, uint8_t(MessageType::PING)});
  check(b.error_is(ErrorCode::TRUNCATED, uint8_t(MessageType::PING)), "error: shorter than a header");
  b.handle(1, {uint8_t(kWebProtocolVersion + 1), uint8_t(MessageType::PING), 5, 0, 0, 0, 0});
  check(b.error_is(ErrorCode::VERSION, uint8_t(MessageType::PING)), "error: other version, its number not read");
  // A page of version 1 (two-byte header) asking for HELLO: told in this version
  b.handle(1, {1, uint8_t(MessageType::HELLO_REQUEST)});
  check(b.error_is(ErrorCode::VERSION, uint8_t(MessageType::HELLO_REQUEST)), "error: version 1 header");
  b.handle(1, {kWebProtocolVersion, 99, 3});
  check(b.error_is(ErrorCode::UNKNOWN_TYPE, 99, 3), "error: unknown type");
  Bytes long_message(zilloscope::kWebMaxMessage + 1, 0);
  long_message[0] = kWebProtocolVersion;
  long_message[1] = 16;
  b.handle(1, long_message);
  check(b.error_is(ErrorCode::TOO_LONG, 16), "error: too long");
}

void test_broadcast_and_reply() {
  Bench b;
  b.api.broadcast(WebApi::message(uint8_t(20)), 5);
  check(b.sent.size() == 1 && b.sent[0].first == zilloscope::kBroadcast && b.excepts[0] == 5 &&
            b.sent[0].second == Bytes{kWebProtocolVersion, 20, 0},
        "broadcast: to every client but the sender, request 0");
  b.sent.clear();
  const uint8_t payload[] = {1, 2};
  b.api.reply(WebRequest{6, 30, 42}, WebApi::message(uint8_t(31), payload, 2));
  check(b.sent.size() == 1 && b.sent[0].first == 6 && b.sent[0].second == Bytes{kWebProtocolVersion, 31, 42, 1, 2},
        "reply: to the request's client, with its number");
  auto built = WebApi::begin_message(uint8_t(40), 100);
  check(built == Bytes{kWebProtocolVersion, 40, 0} && built.capacity() >= 103, "begin_message: header, room reserved");
}

void test_features() {
  Bench b;
  std::vector<std::pair<WebRequest, Bytes>> received;
  auto handler = [&received](const WebRequest &request, const uint8_t *payload, size_t length) {
    received.push_back({request, Bytes(payload, payload + length)});
    return request.type == 18 ? ErrorCode::REFUSED : request.type == 19 ? ErrorCode::BUSY : ErrorCode::NONE;
  };
  check(b.api.add_feature("paint", 16, 18, handler), "feature: added");
  check(!b.api.add_feature("paint", 30, 31, handler), "feature: name taken");
  check(!b.api.add_feature("text", 18, 20, handler), "feature: overlapping types");
  check(!b.api.add_feature("low", 10, 12, handler), "feature: below the features' types");
  check(!b.api.add_feature("empty", 40, 41, nullptr), "feature: without handler");
  check(b.api.add_feature("text", 19, 20, handler), "feature: next types");
  check(b.api.features() == std::vector<std::string>{"paint", "text"}, "feature: names in order");

  b.handle(2, {kWebProtocolVersion, 17, 4, 9, 8});
  check(received.size() == 1 && received[0].first.type == 17 && received[0].first.client == 2 &&
            received[0].first.id == 4 && received[0].second == Bytes{9, 8} && b.sent.empty(),
        "feature: request and payload handed over, nothing sent back");
  b.handle(2, {kWebProtocolVersion, 18, 5});
  check(b.error_is(ErrorCode::REFUSED, 18, 5), "feature: refused message answered, with its number");
  b.handle(2, {kWebProtocolVersion, 19, 6});
  check(b.error_is(ErrorCode::BUSY, 19, 6), "feature: the handler's code answered");
  b.handle(2, {kWebProtocolVersion, 20, 0});
  check(received.size() == 4 && received[3].first.type == 20, "feature: second feature's last type");
  b.handle(2, {kWebProtocolVersion, 21, 0});
  check(b.error_is(ErrorCode::UNKNOWN_TYPE, 21), "feature: past every feature");
}

void test_bytes() {
  Bytes out;
  zilloscope::ByteWriter(out).u8(1).u16(0x0302).u32(0x07060504).text("ab").long_text("cde").bytes("\x09", 1);
  check(out == Bytes{1, 2, 3, 4, 5, 6, 7, 2, 'a', 'b', 3, 0, 'c', 'd', 'e', 9}, "bytes: written little endian");
  zilloscope::ByteReader in(out.data(), out.size());
  const uint8_t a = in.u8();
  const uint16_t b16 = in.u16();
  const uint32_t c = in.u32();
  const std::string t = in.text(), lt = in.long_text();
  const uint8_t *last = in.bytes(1);
  check(a == 1 && b16 == 0x0302 && c == 0x07060504 && t == "ab" && lt == "cde" && last && *last == 9 && in.done(),
        "bytes: read back");
  check(in.u8() == 0 && !in.ok() && !in.done(), "bytes: past the end, failed");
  check(in.text().empty() && in.u32() == 0, "bytes: failed for good");
  const Bytes short_text = {5, 'a', 'b'};
  zilloscope::ByteReader s(short_text.data(), short_text.size());
  check(s.text().empty() && !s.ok(), "bytes: a text longer than what is left");
  zilloscope::ByteReader rest(out.data(), out.size());
  rest.u8();
  check(rest.left() == out.size() - 1 && rest.rest() == out.data() + 1 && rest.ok() && !rest.done(),
        "bytes: what is left");
  Bytes long_name;
  zilloscope::ByteWriter(long_name).text(std::string(300, 'x'));
  check(long_name.size() == 256 && long_name[0] == 255, "bytes: a text cut at 255 bytes");
  uint8_t in_place[6] = {};
  zilloscope::store_be16(in_place, 0x0102);
  zilloscope::store_le32(in_place + 2, 0x06050403);
  check(Bytes(in_place, in_place + 6) == Bytes{1, 2, 3, 4, 5, 6}, "bytes: written in place");
  check(zilloscope::load_be16(in_place) == 0x0102 && zilloscope::load_le32(in_place + 2) == 0x06050403,
        "bytes: read back in place");
}

void test_http_frame() {
  Bytes out;
  const uint8_t one[] = {1, 2, 3};
  check(zilloscope::web_http_frame(out, one, 3) && zilloscope::web_http_frame(out, one, 0),
        "http: framed");
  check(out == Bytes{3, 0, 1, 2, 3, 0, 0}, "http: length u16 then the bytes, one after another");
  const Bytes big(70000, 1);
  check(!zilloscope::web_http_frame(out, big.data(), big.size()) && out.size() == 7, "http: over 65535 dropped");
  const Bytes edge(0xFFFF, 2);
  check(zilloscope::web_http_frame(out, edge.data(), edge.size()) && out[7] == 0xFF && out[8] == 0xFF,
        "http: 65535 kept");
}

void test_json_string() {
  using zilloscope::web_json_string;
  check(web_json_string("") == "\"\"", "json: empty");
  check(web_json_string("a\"b\\c") == "\"a\\\"b\\\\c\"", "json: quote and backslash escaped");
  check(web_json_string(std::string("t\tn\n\x01", 5)) == "\"t\\u0009n\\u000a\\u0001\"", "json: control characters");
  check(web_json_string("Caf\xc3\xa9 \xe2\x80\x94 \x7f") == "\"Caf\xc3\xa9 \xe2\x80\x94 \x7f\"",
        "json: UTF-8 and DEL as they are");
  check(zilloscope::web_json_list({}) == "[]", "json: an empty list");
  check(zilloscope::web_json_list({"a", "b\"\n"}) == "[\"a\",\"b\\\"\\u000a\"]", "json: a list, each string escaped");
}

void test_info() {
  Bench b;
  b.api.add_feature("home", 24, 29, accept_all());
  b.api.add_feature("paint", 16, 20, accept_all());
  zilloscope::WebInfo info;
  info.name = "Salon \"Z\"";
  info.ws_port = 81;
  const std::string json = zilloscope::web_info_json(b.api, info);
  check(json == "{\"name\":\"Salon \\\"Z\\\"\",\"protocol\":" + std::to_string(kWebProtocolVersion) +
                    ",\"width\":35,\"height\":25,\"ws_port\":81,\"esphome_ui\":false,\"home_entities\":[],"
                    "\"features\":[\"home\",\"paint\"]}",
        "info: " + json);
  check(g_vectors == nullptr || g_vectors->same_payload("web_info", json), "vectors: web_info");
  info.esphome_ui = true;
  info.gallery = "http://ha:8771/gallery/z";
  info.home_entities = "[\"light/z\"]";
  const std::string full = zilloscope::web_info_json(b.api, info);
  check(full.find("\"esphome_ui\":true,\"gallery\":\"http://ha:8771/gallery/z\",\"home_entities\":[\"light/z\"]") !=
            std::string::npos,
        "info: gallery and entities: " + full);
  info.ws_token = "0123abcd";
  check(zilloscope::web_info_json(b.api, info).find(",\"ws_token\":\"0123abcd\",") != std::string::npos,
        "info: the WebSocket's token, when web_server has a password");
  // The extensions' tabs: after the features, left out without any (the document above)
  info.tabs = "[{\"name\":\"test\",\"label\":\"Test\",\"description\":\"\"}]";
  const std::string tabbed = zilloscope::web_info_json(b.api, info);
  const std::string end = "],\"tabs\":" + info.tabs + "}";
  check(tabbed.size() >= end.size() && tabbed.compare(tabbed.size() - end.size(), end.size(), end) == 0,
        "info: the extensions' tabs after the features: " + tabbed);
}

// Who may open the channel's WebSocket: no Origin (not a browser), or the display's own page.
void test_origin() {
  using zilloscope::web_origin_allowed;
  check(web_origin_allowed("", "megazillo.local:81", 81, 80), "origin: none, not a browser");
  check(web_origin_allowed("http://megazillo.local", "megazillo.local:81", 81, 80), "origin: the display's page");
  check(web_origin_allowed("http://MegaZillo.local", "megazillo.local:81", 81, 80), "origin: names in any case");
  check(web_origin_allowed("http://192.168.1.5", "192.168.1.5:81", 81, 80), "origin: by its address");
  check(web_origin_allowed("http://192.168.1.5:8080", "192.168.1.5:81", 81, 8080), "origin: web_server's port");
  check(web_origin_allowed("http://[fe80::1]", "[fe80::1]:81", 81, 80), "origin: IPv6");
  check(!web_origin_allowed("http://attacker.example", "megazillo.local:81", 81, 80), "origin: another site");
  check(!web_origin_allowed("http://megazillo.local.attacker.example", "megazillo.local:81", 81, 80),
        "origin: a name that starts like it");
  check(!web_origin_allowed("http://192.168.1.5:8080", "192.168.1.5:81", 81, 80), "origin: another port");
  check(!web_origin_allowed("https://megazillo.local", "megazillo.local:81", 81, 80), "origin: another scheme");
  check(!web_origin_allowed("http://megazillo.local", "megazillo.local:82", 81, 80), "origin: Host on another port");
  check(!web_origin_allowed("http://megazillo.local", "", 81, 80), "origin: no Host");
  check(!web_origin_allowed("null", "megazillo.local:81", 81, 80), "origin: a sandboxed page");
}

// The display's side of the shared messages: what it writes is the file's bytes, what it reads from the file it
// answers as it should.
void test_vectors(const zilloscope_test::WebVectors &v) {
  namespace protocol = zilloscope::web_protocol;
  Bench b;
  b.api.add_feature("home", protocol::home::kFirst, protocol::home::kLast, accept_all());
  b.api.add_feature("paint", protocol::paint::kFirst, protocol::paint::kLast, accept_all());
  b.api.greet(1);
  check(b.sent.size() == 1 && b.sent[0].second == v["hello"], "vectors: hello");
  b.handle(1, v["hello_request"]);
  check(b.sent.size() == 1 && b.sent[0].second == v["hello"], "vectors: hello_request answered by hello");
  b.handle(1, v["ping"]);
  check(b.sent.size() == 1 && b.sent[0].second == v["pong"], "vectors: ping answered by pong");
  Bytes old_ping = v["ping"];
  old_ping[0] = 1;  // the same PING in version 1
  b.handle(1, old_ping);
  check(b.sent.size() == 1 && b.sent[0].second == v["error_version"], "vectors: error_version");
  Bytes http;
  zilloscope::web_http_frame(http, v["pong"].data(), v["pong"].size());
  zilloscope::web_http_frame(http, v["hello"].data(), v["hello"].size());
  check(http == v["http_pong_hello"], "vectors: http_pong_hello");
}

}  // namespace

int main(int argc, char **argv) {
  const zilloscope_test::WebVectors vectors(argc, argv);
  g_vectors = &vectors;
  test_hello();
  test_ping();
  test_errors();
  test_features();
  test_broadcast_and_reply();
  test_bytes();
  test_http_frame();
  test_json_string();
  test_info();
  test_origin();
  test_vectors(vectors);
  std::printf("web protocol: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
