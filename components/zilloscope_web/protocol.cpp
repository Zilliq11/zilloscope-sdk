#include "protocol.h"

#include <algorithm>
#include <cstdio>

namespace zilloscope {

bool web_http_frame(std::vector<uint8_t> &out, const uint8_t *data, size_t length) {
  if (length > 0xFFFF)
    return false;
  out.reserve(out.size() + 2 + length);
  ByteWriter(out).u16(uint16_t(length)).bytes(data, length);
  return true;
}

bool WebApi::add_feature(const std::string &name, uint8_t first_type, uint8_t last_type, Handler handler,
                         Leaver left) {
  if (name.empty() || name.size() > 255 || first_type < kFirstFeatureType || last_type < first_type || !handler)
    return false;
  for (const auto &feature : this->features_) {
    if (feature.name == name || (first_type <= feature.last && feature.first <= last_type))
      return false;
  }
  this->features_.push_back({name, first_type, last_type, std::move(handler), std::move(left)});
  return true;
}

void WebApi::closed(WebClient client) {
  this->clients_.erase(std::remove(this->clients_.begin(), this->clients_.end(), client), this->clients_.end());
  for (const auto &feature : this->features_)
    if (feature.left)
      feature.left(client);
}

std::vector<std::string> WebApi::features() const {
  std::vector<std::string> names;
  for (const auto &feature : this->features_)
    names.push_back(feature.name);
  return names;
}

std::vector<uint8_t> WebApi::begin_message(uint8_t type, size_t reserve) {
  std::vector<uint8_t> out;
  out.reserve(kWebHeader + reserve);
  out.push_back(kWebProtocolVersion);
  out.push_back(type);
  out.push_back(0);
  return out;
}

std::vector<uint8_t> WebApi::message(uint8_t type, const uint8_t *payload, size_t length) {
  std::vector<uint8_t> out = begin_message(type, length);
  if (payload != nullptr)
    out.insert(out.end(), payload, payload + length);
  return out;
}

void WebApi::send(WebClient client, std::vector<uint8_t> message) const {
  if (this->sender_)
    this->sender_(client, kBroadcast, std::move(message));
}

void WebApi::reply(const WebRequest &request, std::vector<uint8_t> message) const {
  if (message.size() >= kWebHeader)
    message[2] = request.id;
  this->send(request.client, std::move(message));
}

void WebApi::broadcast(std::vector<uint8_t> message, WebClient except) const {
  if (this->sender_)
    this->sender_(kBroadcast, except, std::move(message));
}

std::vector<uint8_t> WebApi::hello() const {
  size_t names = 0;
  for (const auto &feature : this->features_)
    names += 3 + feature.name.size();
  std::vector<uint8_t> out = begin_message(MessageType::HELLO, 5 + names);
  ByteWriter payload(out);
  payload.u16(this->width_).u16(this->height_).u8(uint8_t(this->features_.size()));
  for (const auto &feature : this->features_)
    payload.text(feature.name).u8(feature.first).u8(feature.last);
  return out;
}

void WebApi::error_(const WebRequest &request, ErrorCode code) const {
  const uint8_t payload[] = {uint8_t(code), request.type};
  this->reply(request, message(MessageType::ERROR, payload, sizeof(payload)));
}

void WebApi::handle(WebClient client, const uint8_t *data, size_t length) {
  if (client >= 0 && std::find(this->clients_.begin(), this->clients_.end(), client) == this->clients_.end())
    this->clients_.push_back(client);
  // The version first: a client of another version may have another header (version 1: two bytes).
  WebRequest request{client, length > 1 ? data[1] : uint8_t(0), length > 2 ? data[2] : uint8_t(0)};
  if (length == 0) {
    this->error_(request, ErrorCode::TRUNCATED);
    return;
  }
  if (data[0] != kWebProtocolVersion) {
    request.id = 0;
    this->error_(request, ErrorCode::VERSION);
    return;
  }
  if (length < kWebHeader) {
    this->error_(request, ErrorCode::TRUNCATED);
    return;
  }
  if (length > kWebMaxMessage) {
    this->error_(request, ErrorCode::TOO_LONG);
    return;
  }
  const uint8_t *payload = data + kWebHeader;
  const size_t payload_length = length - kWebHeader;
  switch (MessageType(request.type)) {
    case MessageType::HELLO_REQUEST:
      this->reply(request, this->hello());
      return;
    case MessageType::PING:
      if (payload_length != 4) {
        this->error_(request, ErrorCode::TRUNCATED);
        return;
      }
      this->reply(request, message(MessageType::PONG, payload, 4));
      return;
    default:
      break;
  }
  for (const auto &feature : this->features_) {
    if (request.type >= feature.first && request.type <= feature.last) {
      const ErrorCode code = feature.handler(request, payload, payload_length);
      if (code != ErrorCode::NONE)
        this->error_(request, code);
      return;
    }
  }
  this->error_(request, ErrorCode::UNKNOWN_TYPE);
}

// A JSON string: quotes, backslashes and control characters escaped; other bytes as they are (UTF-8).
std::string web_json_string(const std::string &text) {
  std::string out = "\"";
  for (char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char escaped[8];
      std::snprintf(escaped, sizeof(escaped), "\\u%04x", c);
      out += escaped;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

std::string web_json_list(const std::vector<std::string> &items) {
  std::string out = "[";
  for (size_t i = 0; i < items.size(); i++)
    out += (i ? "," : "") + web_json_string(items[i]);
  return out + "]";
}

std::string web_info_json(const WebApi &api, const WebInfo &info) {
  std::string json = "{\"name\":" + web_json_string(info.name) +
                     ",\"protocol\":" + std::to_string(kWebProtocolVersion) +
                     ",\"width\":" + std::to_string(api.width()) + ",\"height\":" + std::to_string(api.height()) +
                     ",\"ws_port\":" + std::to_string(info.ws_port) +
                     ",\"esphome_ui\":" + (info.esphome_ui ? "true" : "false");
  if (!info.gallery.empty())
    json += ",\"gallery\":" + web_json_string(info.gallery);
  if (!info.ws_token.empty())
    json += ",\"ws_token\":" + web_json_string(info.ws_token);
  json += ",\"home_entities\":" + (info.home_entities.empty() ? std::string("[]") : info.home_entities) +
          ",\"features\":[";
  bool first = true;
  for (const auto &feature : api.features()) {
    json += (first ? "" : ",") + web_json_string(feature);
    first = false;
  }
  json += "]";
  if (!info.tabs.empty() && info.tabs != "[]")
    json += ",\"tabs\":" + info.tabs;
  return json + "}";
}

namespace {

std::string lower(std::string text) {
  for (char &c : text)
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
  return text;
}

}  // namespace

bool web_origin_allowed(const std::string &origin, const std::string &host, uint16_t ws_port, uint16_t page_port) {
  if (origin.empty())
    return true;
  static const std::string kScheme = "http://";
  if (lower(origin.substr(0, kScheme.size())) != kScheme || host.empty())
    return false;
  // The host's name (an IPv6 address keeps its brackets) and its port, which must be the channel's
  size_t end = host.size();
  const size_t bracket = host.rfind(']');
  const size_t colon = host.rfind(':');
  if (colon != std::string::npos && (bracket == std::string::npos || colon > bracket)) {
    if (host.substr(colon + 1) != std::to_string(ws_port))
      return false;
    end = colon;
  }
  const std::string page = host.substr(0, end) + (page_port == 80 ? "" : ":" + std::to_string(page_port));
  return lower(origin.substr(kScheme.size())) == lower(page);
}

}  // namespace zilloscope
