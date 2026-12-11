#include "bytes.h"

namespace zilloscope {

bool ByteReader::skip(size_t count) {
  while (count > 0 && this->ok_) {
    if (this->at_ == this->end_ && !this->fetch(1)) {
      this->ok_ = false;
      break;
    }
    const size_t held = size_t(this->end_ - this->at_);
    const size_t step = held < count ? held : count;
    this->at_ += step;
    count -= step;
  }
  return this->ok_;
}

bool ByteReader::fetch(size_t want) {
  size_t held = size_t(this->end_ - this->at_);
  if (held >= want)
    return true;
  if (this->stream_ == nullptr || this->ended_)
    return false;
  // What is held moved to the buffer's start, the buffer grown to `want` if need be, then filled.
  const size_t capacity = want > this->chunk_ ? want : this->chunk_;
  if (held > 0 && this->at_ != this->buffer_.data())
    std::memmove(this->buffer_.data(), this->at_, held);
  if (this->buffer_.size() < capacity)
    this->buffer_.resize(capacity);
  while (held < want) {
    const size_t got = this->stream_->read(this->buffer_.data() + held, this->buffer_.size() - held);
    if (got == 0) {
      this->ended_ = true;
      break;
    }
    held += got;
  }
  this->at_ = this->buffer_.data();
  this->end_ = this->at_ + held;
  return held >= want;
}

}  // namespace zilloscope
