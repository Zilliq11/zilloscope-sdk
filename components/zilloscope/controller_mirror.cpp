// The controller's display state and how a mirror follows it (controller.h): the state the device publishes, the
// states a mirror receives and applies each at its own step, the rewind that replays a scene from its start, and a
// live effect followed from the device's snapshots. Apart from controller.cpp to be read on its own; the same class.
#include "controller.h"

#include <utility>

#include "bytes.h"

namespace zilloscope {

namespace {
constexpr uint32_t kMaxPendingStates = 16;  // received ahead of their step; the oldest dropped beyond
}  // namespace

// ---- live effects followed from snapshots

bool Controller::frame_known() const { return !mirror_ || known_(live_following_); }

bool Controller::mirrorable() const { return known_(false); }

bool Controller::known_(bool live_followed) const {
  // An update: the device publishes nothing until it reboots (its loop busy with the OTA), so a mirror would draw the
  // OTA screen stuck at 0 %; it shows a placeholder instead, the simulator its own frames.
  if (!offline_ && state_ == State::OTA)
    return false;
  if (offline_ || state_ != State::MAIN)
    return true;
  const Mode *mode = current_mode_();
  if (mode != nullptr && !mode->mirrored())
    return false;
  // An effect drawing its capabilities' values, while it has them all (missing one, it draws its unavailable screen),
  // unless the mirror follows it from a snapshot of its state.
  const EffectCapabilities &uses = effect_capabilities_;
  const bool live = effect_ && effects_mode_() && (uses.live & present_) != 0 && (uses.required & ~present_) == 0;
  return !live || live_followed;
}

bool Controller::live_drawn_() const {
  const EffectCapabilities &uses = effect_capabilities_;
  return effect_ && effects_mode_() && (state_ == State::MAIN || state_ == State::NOTIFY) &&
         (uses.required & ~present_) == 0 && (uses.live & present_) != 0;
}

bool Controller::live_followable() const { return !mirror_ && live_drawn_() && effect_->saves_state(); }

bool Controller::live_snapshot(std::vector<uint8_t> &out) const {
  if (!live_followable())
    return false;
  out.clear();
  ByteWriter w(out);
  w.u8(1);  // the snapshot's version
  w.u32(step_);
  w.u32(effect_since_);
  w.text(effects_[size_t(effect_index_)].name);
  w.u32(effect_rng_.state());
  effect_->save_state(w);
  return true;
}

bool Controller::live_state(const uint8_t *data, size_t size) {
  ByteReader r(data, size);
  LiveSnapshot snapshot;
  const uint8_t version = r.u8();
  snapshot.step = r.u32();
  snapshot.effect_since = r.u32();
  snapshot.effect = r.text();
  snapshot.rng = r.u32();
  if (!r.ok() || version != 1)
    return false;
  snapshot.state.assign(data + (size - r.left()), data + size);
  if (live_snapshots_.size() >= 4)
    live_snapshots_.pop_front();
  live_snapshots_.push_back(std::move(snapshot));
  return true;
}

void Controller::live_sensed(uint32_t step, const Sensed &sensed) {
  if (!live_values_.empty() && step - live_values_.back().first - 1 >= 0x80000000u)
    return;  // not after the last one: a value already there
  if (live_values_.size() >= kMaxCatchUpSteps)
    live_values_.pop_front();
  live_values_.emplace_back(step, sensed);
}

// A snapshot taken at the end of step s - 1 (or before, still within reach: the mirror goes back there) of the
// effect running now, started at the same step: loaded, and the mirror follows the effect from there. A snapshot of
// another effect, or of this one before a restart, is dropped; one taken later waits.
bool Controller::apply_live_snapshot_(uint32_t s) {
  while (!live_snapshots_.empty()) {
    const LiveSnapshot &snapshot = live_snapshots_.front();
    const uint32_t back = (s - 1) - snapshot.step;  // how far in the past it was taken
    if (back >= 0x80000000u)
      return false;  // taken later: kept for its step
    const bool same = effect_ && effect_->saves_state() && effect_since_ == snapshot.effect_since &&
                      effects_[size_t(effect_index_)].name == snapshot.effect && back <= kMaxCatchUpSteps &&
                      snapshot.step - effect_since_ < 0x80000000u;
    bool loaded = false;
    if (same) {
      ByteReader r(snapshot.state.data(), snapshot.state.size());
      loaded = effect_->load_state(r) && r.ok();
      if (loaded) {
        effect_rng_.seed(snapshot.rng);
        step_ = snapshot.step;  // the steps after it run next (again, if the mirror had run them)
        live_following_ = true;
      }
    }
    live_snapshots_.pop_front();
    if (loaded)
      return true;
  }
  return false;
}

// ---- display state and mirror

// A mirror of a device that publishes nothing: the offline screen over the scenes that go on beneath
void Controller::set_offline(bool offline, const std::string &since) {
  offline_ = offline;
  offline_since_ = since;
}

std::string Controller::display_state() const {
  const bool notify = state_ == State::NOTIFY;
  DisplayState s;
  s.project = config_.project;
  s.width = config_.width;
  s.height = config_.height;
  s.fingerprint = config_.fingerprint;
  s.at = changed_at_;
  s.state = state_name(state_);
  s.since = state_since_;
  s.mode = mode_;
  s.effect = effect();
  s.effect_since = effect_since_;
  s.notification_type = notify ? current_.type : -1;
  s.notification_since = notify ? current_.since_step : 0;
  s.notification_timeout_ms = notify ? current_.timeout_ms : 0;
  s.brightness = brightness_;
  s.seed = config_.seed;
  s.live = published_live_;
  s.clock = clock_published_;
  s.shift = seed_shift_;
  s.utc_offset = utc_offset_published_;
  s.capabilities = present_;
  s.setup_extension = setup_.extension();
  s.setup_step = setup_.step();
  s.item = item_choice_;
  return encode_display_state(s);
}

void Controller::publish_display_() {
  // The item rotation switch's state from the start (Home Assistant shows it before it is ever set)
  if (!mirror_ && published_rotation_ != int(item_rotation_)) {
    published_rotation_ = int(item_rotation_);
    publish_("item_rotation", item_rotation_ ? "true" : "false");
  }
  const std::string display = display_state();
  if (display != published_display_) {
    published_display_ = display;
    revision_++;
    publish_("display", display);
  }
  if (current_.text != published_text_) {
    published_text_ = current_.text;
    revision_++;
    publish_("notification", published_text_);
  }
}

bool Controller::mirror(const std::string &display_state, const std::string &notification_text) {
  PendingState pending;
  if (!decode_display_state(display_state, pending.state))  // project, size, fingerprint: the mirror module's
    return false;
  mirror_ = true;
  pending.text = notification_text;
  if (pending_.size() >= kMaxPendingStates)
    pending_.pop_front();
  pending_.push_back(std::move(pending));
  return true;
}

// Mirror: runs the steps up to `step`, applying each received display state at its own step; at most step_budget_
// of them, the next tick going on from there.
void Controller::mirror_tick_(uint32_t step) {
  uint32_t gap = step - step_;
  if (gap == 0 || gap > 0x80000000u)
    return;
  if (gap > kMaxCatchUpSteps) {  // long pause (hidden tab): replay the scenes instead of running every step
    replay_screen_ = state_ == State::SPLASH || state_ == State::WAITING;
    replay_effect_ = effect_index_ >= 0;
    step_ = step - 1;
  }
  uint32_t budget = step_budget_ != 0 ? step_budget_ : UINT32_MAX;
  while (step_ != step && budget > 0) {
    const uint32_t s = step_ + 1;
    // Reached (or already late); a state announced for more than kMaxAheadSteps later cannot come from a device on
    // the same clock (a snapshot taken before the device's first step says step 0): applied at once rather than
    // holding the queue forever.
    while (!pending_.empty() &&
           (s - pending_.front().state.at < 0x80000000u || pending_.front().state.at - s > kMaxAheadSteps)) {
      apply_mirror_(pending_.front());
      pending_.pop_front();
    }
    if (replay_screen_ || replay_effect_) {
      rewind_(s);  // the steps from the scenes' start up to s, run by this loop
      continue;
    }
    if (apply_live_snapshot_(s))
      continue;  // from the snapshot's step
    if (live_following_ && live_drawn_()) {
      // The values the device sensed at this step: the effect draws with them, or the mirror waits for them
      while (!live_values_.empty() && live_values_.front().first - s >= 0x80000000u)
        live_values_.pop_front();
      if (!live_values_.empty() && live_values_.front().first == s) {
        sensed_ = live_values_.front().second;
      } else if (step - s > kLiveWaitSteps) {
        live_following_ = false;  // gone for too long: a placeholder until the next snapshot
      } else {
        break;  // held: the frame stays
      }
    }
    run_step_(s);
    budget--;
  }
}

void Controller::apply_mirror_(const PendingState &p) {
  const DisplayState &d = p.state;
  changed_at_ = d.at;
  seed_shift_ = d.shift;
  config_.seed = d.seed;
  brightness_ = d.brightness;
  published_live_ = d.live;
  clock_published_ = d.clock;
  utc_offset_published_ = d.utc_offset;
  // A change that concerns the running effect restarts it on the device: the display state says so (effect_since).
  present_ = d.capabilities;
  setup_.follow(d.setup_extension, d.setup_step);
  item_choice_ = d.item;

  State state = state_;
  for (int s = int(State::SPLASH); s <= int(State::SHUTDOWN); s++)
    if (d.state == state_name(State(s)))
      state = State(s);
  const uint32_t state_since = d.since;
  if (state != state_ || state_since != state_since_) {
    state_ = state;
    state_since_ = state_since;
    // Splash and waiting are stateful: restarted and replayed. Other screens only depend on the time.
    replay_screen_ = state_ == State::SPLASH || state_ == State::WAITING;
    if (!replay_screen_)
      start_screen_();
  }

  mode_ = d.mode;
  const uint32_t effect_since = d.effect_since;
  if (d.effect == kNoEffect) {
    live_following_ = false;
    effect_.reset();
    effect_capabilities_ = EffectCapabilities();
    effect_index_ = -1;
  } else if (d.effect != effect() || effect_since != effect_since_) {
    for (size_t i = 0; i < effects_.size(); i++)
      if (effects_[i].name == d.effect) {
        effect_index_ = int(i);
        effect_since_ = effect_since;
        replay_effect_ = true;
      }
  }

  current_.type = d.notification_type;
  current_.since_step = d.notification_since;
  current_.timeout_ms = d.notification_timeout_ms;
  current_.text = p.text;
}

// Restarts what the last display state changed at the device's start step, and goes back there: the steps from it
// up to `step` are run next (at most kMaxCatchUpSteps: a mirror joining long after the start shows the same scene from
// a later point).
void Controller::rewind_(uint32_t step) {
  uint32_t origin = step;
  auto older = [&](uint32_t since) {
    if (step - since < 0x80000000u && step - since > step - origin)
      origin = since;
  };
  if (replay_screen_) {
    start_screen_();
    older(state_since_);
  }
  if (replay_effect_) {
    if (effect_index_ >= 0)
      start_effect_at_(effect_index_, effect_since_);
    older(effect_since_);
  }
  replay_screen_ = replay_effect_ = false;
  uint32_t back = step - origin;
  if (back > kMaxCatchUpSteps)
    back = kMaxCatchUpSteps;
  step_ = step - back - 1;  // from the start step itself, drawn with 0 ms elapsed
}

}  // namespace zilloscope
