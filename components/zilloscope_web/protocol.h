#pragma once
// The web channel of a display (PLAN-WEB): the messages its page exchanges with it, over the WebSocket, or over
// HTTP as a fallback. No platform dependency: the ESPHome binding (zilloscope_web_esphome.*) and the simulator only
// carry the bytes; this decodes them, answers, and hands each message to the feature that owns its type.
//
// A message, binary, little endian:
//   byte 0  protocol version (kWebProtocolVersion)
//   byte 1  type (MessageType; the features own the types from kFirstFeatureType)
//   byte 2  request: a number the client gives a message whose answer it waits for (1 to 255; 0: none). The
//           device's answers to that message, its errors included, carry it back; what the device sends on its own
//           (a broadcast, a change another client made) carries 0. Two requests of a page in flight at once, or an
//           answer and another client's broadcast of the same type, are told apart by it.
//   then    the payload of the type
//
// Built-in types:
//   HELLO_REQUEST  client -> device, the client's first message (ESP-IDF calls no handler when a WebSocket opens).
//   HELLO  device -> client, the answer: width u16, height u16, feature count u8, then for each feature its name
//          (length u8, then the bytes) and its first and last types (u8, u8).
//   PING   client -> device: a token u32; answered by PONG with the same token, once the device's loop handled it
//          (what the bench of PLAN-WEB step W2 measured).
//   ERROR  device -> client: a code (ErrorCode) u8, then the type it answers u8.
// A message of another version is answered by ERROR VERSION in this version: a page that reads the version byte of
// what comes back can tell it speaks another protocol (and /zilloscope/info gives the device's, web_info_json).
//
// Messages are handled in the device's loop, one at a time: a feature may change the controller from its handler.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../zilloscope/bytes.h"

#include "protocol_types.h"

namespace zilloscope {

// The numbers come from protocol.json (protocol_types.h, written by tools/gen_protocol.py), as the page's and the
// relay's do. 2: the request byte in the header (1: version and type only).
constexpr uint8_t kWebProtocolVersion = web_protocol::kVersion;
constexpr size_t kWebHeader = web_protocol::kHeader;
// A message read from a client is at most this long (a WebSocket frame, a POST body); longer ones are refused.
constexpr size_t kWebMaxMessage = web_protocol::kMaxMessage;

enum class MessageType : uint8_t {
  HELLO = web_protocol::kHello,
  HELLO_REQUEST = web_protocol::kHelloRequest,
  PING = web_protocol::kPing,
  PONG = web_protocol::kPong,
  ERROR = web_protocol::kError,
};
constexpr uint8_t kFirstFeatureType = web_protocol::kFirstFeatureType;

enum class ErrorCode : uint8_t {
  NONE = web_protocol::kErrorNone,                 // not an error: what a feature's handler returns for a message it took
  TRUNCATED = web_protocol::kErrorTruncated,       // shorter than a header, or than its type's payload
  VERSION = web_protocol::kErrorVersion,           // another protocol version
  UNKNOWN_TYPE = web_protocol::kErrorUnknownType,  // no built-in type nor feature owns it
  TOO_LONG = web_protocol::kErrorTooLong,          // over kWebMaxMessage
  REFUSED = web_protocol::kErrorRefused,           // a feature refused it (invalid payload, wrong mode, no room...)
  BUSY = web_protocol::kErrorBusy,  // another client's work holds what it asks for (an upload): to try again later
};

// Who a message comes from or goes to. The platform numbers its clients as it likes (the socket of a WebSocket
// client); kBroadcast is every connected client.
using WebClient = int;
constexpr WebClient kBroadcast = web_protocol::kBroadcastClient;

// The HTTP fallback (POST /zilloscope/message): one message in the body, the device's answers to it in the response,
// each framed as its length u16, then its bytes (web_http_frame; read by the page's channel.ts and the simulator's
// web.ts). Its clients have this number: not connected, they get no broadcast.
constexpr WebClient kWebHttpClient = web_protocol::kHttpClient;
// Appends a framed answer to `out`; false, and nothing appended, past 65535 bytes.
bool web_http_frame(std::vector<uint8_t> &out, const uint8_t *data, size_t length);

// A message being handled: who sent it, its type and its request number (0: none).
struct WebRequest {
  WebClient client;
  uint8_t type;
  uint8_t id;
};

class WebApi {
 public:
  // How the platform sends a message to a client, or to every client but `except` (client kBroadcast; except
  // kBroadcast too: to every client). The message is the platform's: it keeps it without a copy (one buffer for
  // every client of a broadcast).
  using Sender = std::function<void(WebClient client, WebClient except, std::vector<uint8_t> &&message)>;
  // A feature's handler: the message and its payload. NONE takes it; another code refuses it, answered by an ERROR
  // with that code (REFUSED, BUSY).
  using Handler = std::function<ErrorCode(const WebRequest &request, const uint8_t *payload, size_t length)>;
  // What a feature does when a client leaves (what it kept for that client: an upload in progress).
  using Leaver = std::function<void(WebClient client)>;

  WebApi(uint16_t width = 0, uint16_t height = 0) : width_(width), height_(height) {}
  void set_size(uint16_t width, uint16_t height) {
    this->width_ = width;
    this->height_ = height;
  }
  uint16_t width() const { return this->width_; }
  uint16_t height() const { return this->height_; }

  void set_sender(Sender sender) { this->sender_ = std::move(sender); }
  // A feature owns the types first..last (from kFirstFeatureType, not overlapping another feature's). False if the
  // name or the types are taken, or the types not a feature's. `left`, optional: called by closed().
  bool add_feature(const std::string &name, uint8_t first_type, uint8_t last_type, Handler handler,
                   Leaver left = nullptr);
  std::vector<std::string> features() const;

  // A message from a client, in the device's loop: answers or dispatches it.
  void handle(WebClient client, const uint8_t *data, size_t length);
  // A client has left (its WebSocket closed), in the device's loop: each feature forgets it. The platform numbers
  // its clients by socket, which a later client may get again.
  void closed(WebClient client);
  // A connected client (a WebSocket) has sent a message and not left since: someone to send broadcasts to. The HTTP
  // fallback's clients (negative numbers) are not connected.
  bool has_clients() const { return !this->clients_.empty(); }
  // Sends HELLO to a client (what HELLO_REQUEST is answered with).
  void greet(WebClient client) const { this->send(client, this->hello()); }

  // A message of a type, its header written (request 0) and room reserved for a payload of `reserve` bytes, to
  // append in place (ByteWriter): a large payload is written once, not built aside and copied.
  static std::vector<uint8_t> begin_message(uint8_t type, size_t reserve = 0);
  static std::vector<uint8_t> begin_message(MessageType type, size_t reserve = 0) {
    return begin_message(uint8_t(type), reserve);
  }
  // A whole message, from a payload.
  static std::vector<uint8_t> message(uint8_t type, const uint8_t *payload = nullptr, size_t length = 0);
  static std::vector<uint8_t> message(MessageType type, const uint8_t *payload = nullptr, size_t length = 0) {
    return message(uint8_t(type), payload, length);
  }
  static std::vector<uint8_t> message(uint8_t type, const std::string &payload) {
    return message(type, reinterpret_cast<const uint8_t *>(payload.data()), payload.size());
  }
  // To a client, on the device's own (request 0).
  void send(WebClient client, std::vector<uint8_t> message) const;
  // The answer to a request: to its client, with its request number.
  void reply(const WebRequest &request, std::vector<uint8_t> message) const;
  // To every client but `except` (what one client drew, for the others: the same state in every browser).
  void broadcast(std::vector<uint8_t> message, WebClient except = kBroadcast) const;
  std::vector<uint8_t> hello() const;
  // ERROR with that code, to a request answered later (its handler returned NONE).
  void refuse(const WebRequest &request, ErrorCode code) const { this->error_(request, code); }

 private:
  void error_(const WebRequest &request, ErrorCode code) const;

  struct Feature {
    std::string name;
    uint8_t first, last;
    Handler handler;
    Leaver left;
  };
  uint16_t width_, height_;
  std::vector<Feature> features_;
  Sender sender_;
  std::vector<WebClient> clients_;  // a few at most (the platform's limit)
};

// A JSON string, for the features' JSON payloads: quotes, backslashes and control characters escaped.
std::string web_json_string(const std::string &text);
// A JSON list of strings, each as web_json_string writes it.
std::string web_json_list(const std::vector<std::string> &items);

// What /zilloscope/info says of a display, the first thing its page reads (web/embed/src/channel.ts, Info): the
// device's binding and the simulator serve the same document. The size, the protocol version and the features come
// from the channel; the rest from the platform.
struct WebInfo {
  std::string name;
  uint16_t ws_port = 81;
  bool esphome_ui = false;           // ESPHome's interface served in the page
  std::string gallery;               // the add-on's gallery of the display, empty: none
  std::string home_entities = "[]";  // a JSON list of "domain/name": the entities the home tab drives
  std::string ws_token;              // to give in the WebSocket's address (/ws?token=…), empty: none asked
  // A JSON list of the tabs the extensions bring ({name, label, description}: registry.py, extension_tabs), "[]" or
  // empty for none: then left out of the document.
  std::string tabs = "[]";
};
std::string web_info_json(const WebApi &api, const WebInfo &info);

// Whether a browser may open the channel's WebSocket: web_server's rule for its own port (ESPHome's
// is_origin_allowed), applied to the channel's. A request without Origin is not a browser's (the add-on's relay):
// allowed. A browser's only from the display's own page, the host of the request (its Host header, on ws_port) on
// web_server's port (page_port). Browsers do not apply the same-origin rule to WebSockets: without this check, a page
// of any site could drive the display.
bool web_origin_allowed(const std::string &origin, const std::string &host, uint16_t ws_port, uint16_t page_port);

}  // namespace zilloscope
