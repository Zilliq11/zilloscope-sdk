#include "live_feature.h"

#include <algorithm>
#include <utility>

#include "../zilloscope/live_state.h"

namespace zilloscope {

bool LiveFeature::attach(WebApi &api, std::function<Controller *()> controller) {
  this->api_ = &api;
  this->controller_ = std::move(controller);
  return api.add_feature(
      "live", web_protocol::live::kFirst, web_protocol::live::kLast,
      [this](const WebRequest &request, const uint8_t *payload, size_t length) {
        return this->handle_(request, payload, length);
      },
      [this](WebClient client) { this->left_(client); });
}

Controller *LiveFeature::bind_() {
  Controller *c = this->controller_ ? this->controller_() : nullptr;
  if (c != nullptr && c != this->bound_) {
    this->bound_ = c;
    c->set_live_recorder([this](uint32_t step, const Sensed &sensed, CapabilityMask live) {
      if (this->subscribers_.empty())
        return;
      if (this->pending_.size() >= kMaxPending)
        this->pending_.erase(this->pending_.begin());
      this->pending_.push_back({step, sensed, live});
    });
  }
  return c;
}

ErrorCode LiveFeature::handle_(const WebRequest &request, const uint8_t *payload, size_t length) {
  Controller *c = this->bind_();
  if (c == nullptr || request.type != kSubscribe || length != 1 || payload[0] > 1 || request.client < 0)
    return ErrorCode::REFUSED;  // SNAPSHOT and SENSED are the device's; the HTTP fallback's clients are not connected
  auto at = std::find(this->subscribers_.begin(), this->subscribers_.end(), request.client);
  if (payload[0] == 0) {
    if (at != this->subscribers_.end())
      this->subscribers_.erase(at);
    if (this->subscribers_.empty())
      this->forget_();
    return ErrorCode::NONE;
  }
  if (at == this->subscribers_.end())
    this->subscribers_.push_back(request.client);
  if (!c->live_followable())
    return ErrorCode::NONE;
  this->send_snapshot_(*c, &request);
  if (this->subscribers_.size() == 1) {  // the only one: that snapshot was every subscriber's, update() follows on
    this->followed_ = true;
    this->effect_ = c->effect();
    this->since_ = c->effect_since();
    this->snapshot_step_ = c->step();
  }
  return ErrorCode::NONE;
}

void LiveFeature::left_(WebClient client) {
  this->subscribers_.erase(std::remove(this->subscribers_.begin(), this->subscribers_.end(), client),
                           this->subscribers_.end());
  if (this->subscribers_.empty())
    this->forget_();
}

void LiveFeature::forget_() {
  this->pending_.clear();
  this->followed_ = false;
}

void LiveFeature::update() {
  Controller *c = this->bind_();
  if (c == nullptr || this->api_ == nullptr || this->subscribers_.empty())
    return;
  const bool followed = c->live_followable();
  if (!followed) {
    this->flush_();
    this->followed_ = false;
    return;
  }
  const std::string effect = c->effect();
  const bool changed = !this->followed_ || effect != this->effect_ || c->effect_since() != this->since_;
  this->followed_ = true;
  if (changed) {
    this->effect_ = effect;
    this->since_ = c->effect_since();
  }
  if (changed || c->step() - this->snapshot_step_ >= kSnapshotEvery) {
    this->flush_();  // the values up to the snapshot's step first
    this->send_snapshot_(*c, nullptr);
    return;
  }
  if (this->pending_.size() >= kStepsPerMessage)
    this->flush_();
}

void LiveFeature::send_snapshot_(const Controller &c, const WebRequest *request) {
  if (!c.live_snapshot(this->snapshot_))
    return;
  const size_t size = this->snapshot_.size();
  const size_t parts = (size + kPartBytes - 1) / kPartBytes;
  if (parts > 255)
    return;  // over 250 KB: no effect saves that much
  const uint16_t number = this->snapshot_number_++;
  for (size_t i = 0; i < parts; i++) {
    const size_t from = i * kPartBytes, count = std::min(kPartBytes, size - from);
    std::vector<uint8_t> message = WebApi::begin_message(kSnapshot, 4 + count);
    ByteWriter(message).u16(number).u8(uint8_t(i)).u8(uint8_t(parts)).bytes(this->snapshot_.data() + from, count);
    if (request != nullptr)
      this->api_->reply(*request, std::move(message));
    else
      this->send_all_(message);
  }
  if (request == nullptr)
    this->snapshot_step_ = c.step();
}

void LiveFeature::flush_() {
  size_t at = 0;
  while (at < this->pending_.size()) {
    const size_t count = std::min(kStepsPerMessage, this->pending_.size() - at);
    std::vector<uint8_t> message = WebApi::begin_message(kSensed, 1 + count * 24);
    message.push_back(uint8_t(count));
    ByteWriter out(message);
    for (size_t i = at; i < at + count; i++) {
      out.u32(this->pending_[i].step);
      write_sensed(out, this->pending_[i].sensed, this->pending_[i].live);
    }
    this->send_all_(message);
    at += count;
  }
  this->pending_.clear();
}

void LiveFeature::send_all_(const std::vector<uint8_t> &message) const {
  for (WebClient client : this->subscribers_)
    this->api_->send(client, message);
}

bool LiveReader::read(Controller &mirror, const uint8_t *message, size_t length) {
  if (length < kWebHeader || message[0] != kWebProtocolVersion)
    return false;
  const uint8_t type = message[1];
  ByteReader in(message + kWebHeader, length - kWebHeader);
  if (type == LiveFeature::kSnapshot) {
    const uint16_t number = in.u16();
    const uint8_t index = in.u8(), count = in.u8();
    if (!in.ok() || count == 0 || index >= count)
      return false;
    if (index == 0) {
      this->parts_.clear();
      this->number_ = number;
    } else if (number != this->number_ || index != this->next_) {
      this->next_ = 0;  // a part missed: this snapshot is lost
      this->parts_.clear();
      return false;
    }
    this->parts_.insert(this->parts_.end(), in.rest(), in.rest() + in.left());
    this->next_ = uint8_t(index + 1);
    if (this->next_ < count)
      return true;
    this->next_ = 0;
    const bool taken = mirror.live_state(this->parts_.data(), this->parts_.size());
    this->parts_.clear();
    if (taken)
      this->snapshots_++;
    else
      this->refused_++;
    return taken;
  }
  if (type != LiveFeature::kSensed)
    return false;
  const size_t count = in.u8();
  ByteReader values(in.rest(), in.left());
  if (!in.ok() || count == 0 || count > LiveFeature::kStepsPerMessage)
    return false;
  for (size_t i = 0; i < count; i++) {
    const uint32_t step = values.u32();
    const Sensed sensed = read_sensed(values);
    if (!values.ok())
      return false;
    mirror.live_sensed(step, sensed);
  }
  return values.done();
}

}  // namespace zilloscope
