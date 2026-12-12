#include "controller.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "hash.h"
#include "value_format.h"
#include "setup_screen.h"

namespace zilloscope {

namespace {
constexpr uint32_t kMaxQueue = 16;
constexpr uint32_t kMaxStepsPerTick = 30;  // a device late by more than ~1 s shifts its scenes instead
// A step back by at most this (10 s: a clock corrected a little) waits for the time to catch up; further back, it is a
// clock jump like a forward one. The steps before the time (numbered from the start) jump to those of the epoch, which
// go round 2^32 every 1.6 days: half the time that jump looks like a step back of more than 2^31.
constexpr uint32_t kMaxStepsBack = 300;

// text cut to at most max bytes, before a UTF-8 character rather than inside it
std::string cut_utf8(const std::string &text, size_t max) {
  if (text.size() <= max)
    return text;
  size_t end = max;
  while (end > 0 && (uint8_t(text[end]) & 0xC0) == 0x80)  // a continuation byte: back to its character's start
    end--;
  return text.substr(0, end);
}

}  // namespace

const char *state_name(State state) {
  switch (state) {
    case State::WAITING: return "waiting";
    case State::SPLASH: return "splash";
    case State::MAIN: return "main";
    case State::NOTIFY: return "notify";
    case State::OTA: return "ota";
    case State::SHUTDOWN: return "shutdown";
  }
  return "unknown";
}

Controller::Controller(const ControllerConfig &config, Registry &registry)
    : config_(config),
      registry_(registry),
      canvas_(config.width, config.height),
      effect_canvas_(config.width, config.height),
      offline_canvas_(config.width, config.height) {
  brightness_ = config.max_brightness;
  stream_rgb_.assign(size_t(config.width) * config.height * 3, 0);
  arbiter_.configure(config.e131_universe, e131_universe_count());
  for (size_t i = 0; i < kCapabilityCount; i++) {
    if ((config.capabilities & capability_bit(Capability(i))) == 0)
      continue;
    const char *name = kCapabilityNames[i];
    std::unique_ptr<Extension> made = registry_.extensions().make(name, extension_params_(name), registry_);
    if (made)
      extensions_.push_back(std::move(made));
  }
}

Extension *Controller::extension(const std::string &name) const {
  for (const auto &made : extensions_)
    if (made->name() == name)
      return made.get();
  return nullptr;
}

bool Controller::add_extension(const std::string &name) {
  if (extension(name) != nullptr)
    return false;
  std::unique_ptr<Extension> made = registry_.extensions().make(name, extension_params_(name), registry_);
  if (!made)
    return false;
  made->set_publisher(extension_publisher_);
  extensions_.push_back(std::move(made));
  return true;
}

void Controller::set_extension_publisher(Extension::Publisher publisher) {
  extension_publisher_ = std::move(publisher);
  for (const auto &made : extensions_)
    made->set_publisher(extension_publisher_);
}

bool Controller::extension_control(const std::string &name, const std::string &key, const std::string &value) {
  Extension *found = extension(name);
  if (found == nullptr)
    return false;
  DeclaredSetting *setting = find_setting_(name, key);
  if (setting != nullptr && setting->value != value) {
    setting->value = value;
    // Kept at once (a failed save keeps it in memory only: the next start takes the stored or initial value again).
    if (settings_store_ != nullptr)
      settings_store_->save(name, key, setting->version, value);
  }
  found->on_control(key, value);
  if (setting != nullptr && extension_publisher_)  // every view (Home Assistant, the page) shows the value kept
    extension_publisher_(name, key, value);
  return true;
}

void Controller::add_extension_setting(const std::string &extension, const std::string &key,
                                       const std::string &initial, uint32_t version) {
  DeclaredSetting *known = find_setting_(extension, key);
  if (known != nullptr) {
    known->value = initial;
    known->version = version;
    return;
  }
  settings_.push_back({extension, key, initial, version});
}

const std::string *Controller::extension_setting(const std::string &extension, const std::string &key) const {
  for (const DeclaredSetting &setting : settings_)
    if (setting.extension == extension && setting.key == key)
      return &setting.value;
  return nullptr;
}

Controller::DeclaredSetting *Controller::find_setting_(const std::string &extension, const std::string &key) {
  for (DeclaredSetting &setting : settings_)
    if (setting.extension == extension && setting.key == key)
      return &setting;
  return nullptr;
}

// ---- setup assistants (setup.h)

namespace {
// A setup result's key in the settings store, beside the declared settings; and the day it was applied
std::string setup_key(const std::string &key) { return "setup." + key; }
const char kSetupDay[] = "setup.@day";
}  // namespace

SetupProcedure *Controller::setup_procedure_(const std::string &name) const {
  Extension *found = extension(name);
  return found != nullptr ? found->setup() : nullptr;
}

const SetupInfo *Controller::setup_info(const std::string &name) const {
  SetupProcedure *procedure = setup_procedure_(name);
  return procedure != nullptr ? &procedure->info() : nullptr;
}

SetupValues Controller::setup_values(const std::string &name) const {
  SetupCache &cache = setup_cache_[name];
  if (cache.values_known)
    return cache.values;
  SetupProcedure *procedure = setup_procedure_(name);
  SetupValues values;
  if (procedure == nullptr || !load_setup_(name, procedure->info(), values)) {
    const auto found = setup_defaults_.find(name);
    values = found != setup_defaults_.end() ? found->second : SetupValues();
  }
  cache.values = values;
  cache.values_known = true;
  return values;
}

std::vector<std::string> Controller::setup_procedures() const {
  std::vector<std::string> names;
  for (const auto &made : extensions_)
    if (made->setup() != nullptr)
      names.push_back(made->name());
  return names;
}

bool Controller::load_setup_(const std::string &name, const SetupInfo &info, SetupValues &kept) const {
  kept.clear();
  if (settings_store_ == nullptr || info.results.empty())
    return false;
  for (const std::string &key : info.results) {
    std::string value;
    if (!settings_store_->load(name, setup_key(key), info.version, value)) {
      kept.clear();
      return false;
    }
    kept[key] = value;
  }
  return true;
}

void Controller::use_setup_(const std::string &name, SetupProcedure &procedure) const {
  procedure.use(setup_values(name));
}

void Controller::add_setup_default(const std::string &name, const std::string &key, const std::string &value) {
  setup_defaults_[name][key] = value;
  setup_cache_.erase(name);
}

std::string Controller::setup_state(const std::string &name) const {
  SetupCache &cache = setup_cache_[name];
  if (!cache.state_known) {
    cache.state = setup_state_read_(name);
    cache.state_known = true;
  }
  return cache.state;
}

std::string Controller::setup_state_read_(const std::string &name) const {
  SetupProcedure *procedure = setup_procedure_(name);
  SetupValues kept;
  if (procedure != nullptr && load_setup_(name, procedure->info(), kept)) {
    std::string day;
    if (settings_store_ != nullptr && settings_store_->load(name, kSetupDay, procedure->info().version, day) &&
        !day.empty())
      return "set " + day;
    return "set";
  }
  const auto found = setup_defaults_.find(name);
  return found != setup_defaults_.end() && !found->second.empty() ? "from YAML" : "not set";
}

void Controller::publish_setup_state_(const std::string &name) {
  if (extension_publisher_)
    extension_publisher_(name, "setup_state", setup_state(name));
}

bool Controller::setup_kept(const std::string &name) const {
  SetupProcedure *procedure = setup_procedure_(name);
  SetupValues kept;
  return procedure != nullptr && load_setup_(name, procedure->info(), kept);
}

bool Controller::setup_begin(const std::string &name) {
  SetupProcedure *procedure = setup_procedure_(name);
  if (mirror_ || procedure == nullptr || procedure->info().steps.empty() || !setup_extension_.empty() ||
      (state_ != State::MAIN && state_ != State::NOTIFY))
    return false;
  setup_extension_ = name;
  setup_step_ = 0;
  setup_live_.clear();
  procedure->begin(step_context_(present_));
  changed_();
  return true;
}

bool Controller::setup_command(const std::string &key, const std::string &value) {
  SetupProcedure *procedure = setup_procedure_(setup_extension_);
  if (procedure == nullptr || mirror_)
    return false;
  const std::vector<SetupStepInfo> &steps = procedure->info().steps;
  if (setup_step_ < steps.size())
    for (const SetupControl &control : steps[setup_step_].controls)
      if (control.key == key && control.kind == SetupControl::Kind::SLIDER) {
        // A slider's value: wholly a finite number, bounded by its control (setup.h)
        const float number = text_float(value, NAN);
        if (std::isnan(number))
          return false;
        char text[24];
        std::snprintf(text, sizeof(text), "%g", double(std::fmin(control.max, std::fmax(control.min, number))));
        procedure->on_command(setup_step_, key, text);
        return true;
      }
  procedure->on_command(setup_step_, key, value);
  return true;
}

bool Controller::setup_ready() const {
  SetupProcedure *procedure = setup_procedure_(setup_extension_);
  return procedure != nullptr && procedure->ready(setup_step_);
}

bool Controller::setup_next() {
  SetupProcedure *procedure = setup_procedure_(setup_extension_);
  if (procedure == nullptr || mirror_ || !procedure->ready(setup_step_))
    return false;
  const SetupInfo &info = procedure->info();
  if (setup_step_ + 1 < info.steps.size()) {
    setup_step_++;
    setup_live_.clear();
    changed_();
    return true;
  }
  // The last step: applied. The result is kept under the procedure's version, then handed to the extension.
  if (!info.results.empty()) {
    const SetupValues result = procedure->result();
    if (settings_store_ != nullptr)
      for (const std::string &key : info.results) {
        const auto found = result.find(key);
        settings_store_->save(setup_extension_, setup_key(key), info.version,
                              found != result.end() ? found->second : std::string());
      }
    if (settings_store_ != nullptr) {
      char day[24] = "";
      if (clock_.valid)
        std::snprintf(day, sizeof(day), "%04d-%02d-%02d", int(clock_.year), int(clock_.month), int(clock_.day));
      settings_store_->save(setup_extension_, kSetupDay, info.version, day);
    }
    setup_cache_.erase(setup_extension_);
    procedure->use(result);
    publish_setup_state_(setup_extension_);
  }
  end_setup_();
  return true;
}

bool Controller::setup_cancel() {
  SetupProcedure *procedure = setup_procedure_(setup_extension_);
  if (procedure == nullptr || mirror_)
    return false;
  if (!procedure->info().results.empty())
    use_setup_(setup_extension_, *procedure);
  end_setup_();
  return true;
}

bool Controller::setup_reset(const std::string &name) {
  SetupProcedure *procedure = setup_procedure_(name);
  if (procedure == nullptr || mirror_ || setup_extension_ == name)
    return false;
  if (procedure->info().results.empty())
    return true;
  if (settings_store_ != nullptr) {
    for (const std::string &key : procedure->info().results)
      settings_store_->erase(name, setup_key(key));
    settings_store_->erase(name, kSetupDay);
  }
  setup_cache_.erase(name);
  use_setup_(name, *procedure);  // the YAML's values
  publish_setup_state_(name);
  return true;
}

void Controller::end_setup_() {
  setup_extension_.clear();
  setup_step_ = 0;
  setup_live_.clear();
  changed_();
}

// The setup screen of the running session; the procedure's text from the extension (a mirror has the same ones),
// or the extension's name alone if it does not have it.
void Controller::render_setup_() {
  SetupProcedure *procedure = setup_procedure_(setup_extension_);
  if (procedure == nullptr || procedure->info().steps.empty()) {
    draw_setup(canvas_, upper_text(setup_extension_), setup_step_, 0, "");
    return;
  }
  const SetupInfo &info = procedure->info();
  const size_t step = std::min<size_t>(setup_step_, info.steps.size() - 1);
  draw_setup(canvas_, info.title, step, info.steps.size(), info.steps[step].instruction);
}

bool Controller::extension_service(const std::string &name, const std::string &service, const ServiceArgs &args) {
  if (name == kCoreExtension)
    return call(service, args);
  Extension *found = extension(name);
  return found != nullptr && found->on_service(service, args);
}

// ---- configuration

bool Controller::set_screen(const std::string &slot_name_text, const std::string &type, const Params &params) {
  if (slot_name_text == kNotificationSlot) {
    notification_screen_ = registry_.notifications().make(type, params, registry_);
    return notification_screen_ != nullptr;
  }
  Slot slot;
  if (!slot_from_name(slot_name_text, slot) || !registry_.screens().has(type))
    return false;
  screen_types_[size_t(slot)] = {slot_name_text, type, params};
  // Splash and waiting are created at each start (start_screen_); the others once, here.
  if (slot != Slot::WAITING && slot != Slot::SPLASH)
    screens_[size_t(slot)] = registry_.screens().make(type, params, registry_);
  return true;
}

bool Controller::add_mode(const std::string &name, const std::string &type, const Params &params) {
  if (!valid_item_name(name) || mode_index_(name) >= 0)
    return false;
  std::unique_ptr<Mode> mode = registry_.modes().make(type, params, registry_);
  if (!mode)
    return false;
  mode->set_name(name);
  modes_.push_back(std::move(mode));
  return true;
}

bool Controller::add_effect(const std::string &name, const std::string &type, const Params &params) {
  if (!valid_item_name(name) || !registry_.effects().has(type))
    return false;
  for (const auto &effect : effects_)
    if (effect.name == name)
      return false;
  effects_.push_back({name, type, params});
  return true;
}

bool Controller::redefine_effect(const std::string &name, const std::string &type, const Params &params) {
  if (!valid_item_name(name) || !registry_.effects().has(type))
    return false;
  for (size_t i = 0; i < effects_.size(); i++) {
    if (effects_[i].name != name)
      continue;
    effects_[i].type = type;
    effects_[i].params = params;
    if (!mirror_ && effect_ && effect_index_ == int(i))
      start_effect_(int(i));
    return true;
  }
  effects_.push_back({name, type, params});
  return true;
}

bool Controller::redefine_mode(const std::string &name, const std::string &type, const Params &params) {
  const int index = mode_index_(name);
  if (index < 0)
    return add_mode(name, type, params);
  std::unique_ptr<Mode> mode = registry_.modes().make(type, params, registry_);
  if (!mode)
    return false;
  mode->set_name(name);
  modes_[size_t(index)] = std::move(mode);
  changed_();
  return true;
}

bool Controller::ready() const {
  if (config_.width == 0 || config_.height == 0 || modes_.empty() || !notification_screen_)
    return false;
  for (size_t i = 0; i < size_t(Slot::COUNT); i++) {
    const bool stateful = Slot(i) == Slot::SPLASH || Slot(i) == Slot::WAITING;
    if (screen_types_[i].type.empty() || (!stateful && !screens_[i]))
      return false;
  }
  return true;
}

std::vector<InputSpec> Controller::inputs() const {
  std::vector<InputSpec> all;
  for (const auto &mode : modes_)
    for (auto &spec : mode->inputs())
      all.push_back(spec);
  return all;
}

std::vector<std::string> Controller::modes() const {
  std::vector<std::string> names;
  for (const auto &mode : modes_)
    names.push_back(mode->name());
  return names;
}

const char *Controller::mode_type(const std::string &name) const {
  const int index = mode_index_(name);
  return index < 0 ? "" : modes_[index]->type();
}

std::vector<std::string> Controller::effects() const {
  std::vector<std::string> names;
  for (const auto &effect : effects_)
    names.push_back(effect.name);
  return names;
}

int Controller::mode_index_(const std::string &name) const {
  for (size_t i = 0; i < modes_.size(); i++)
    if (modes_[i]->name() == name)
      return int(i);
  return -1;
}

Mode *Controller::current_mode_() const {
  const int index = mode_index_(mode_);
  return index < 0 ? nullptr : modes_[index].get();
}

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

Mode *Controller::find_mode_of_type(const std::string &type) const {
  for (const auto &mode : modes_)
    if (type == mode->type())
      return mode.get();
  return nullptr;
}

bool Controller::effects_mode_() const {
  const Mode *mode = current_mode_();
  return mode != nullptr && std::strcmp(mode->type(), kEffectsModeType) == 0;
}

std::string Controller::default_mode_() const {
  if (!config_.default_mode.empty() && mode_index_(config_.default_mode) >= 0)
    return config_.default_mode;
  return modes_.empty() ? std::string() : modes_[0]->name();
}

void Controller::set_offline(bool offline, const std::string &since) {
  offline_ = offline;
  offline_since_ = since;
}

void Controller::set_brightness_percent(float percent) {
  brightness_percent_ = std::min(100.0f, std::max(0.0f, percent));
  update_brightness_();
}

void Controller::set_display_on(bool on) {
  display_on_ = on;
  if (!mirror_) {
    const StepContext context = step_context_(present_);
    for (const auto &made : extensions_)
      made->on_display_power(on, context);
  }
  if (on)  // switched on by hand during a rule's darkness: lit, and the rule counts again
    rule_off_ = false;
  update_brightness_();
}

void Controller::update_brightness_() {
  uint8_t brightness = 0;
  // Home Assistant's percentage, the ceiling of the limit the extensions' rules set (the light capability's)
  const float percent = std::min(brightness_percent_, rule_limit_);
  if (display_on_ && !rule_off_ && percent > 0)  // 1 at least: a low percentage must not look like "off"
    brightness = uint8_t(std::max(1L, std::lround(config_.max_brightness * percent / 100.0f)));
  if (brightness == brightness_)
    return;
  brightness_ = brightness;
  changed_();
}

void Controller::setup() {
  started_ = false;
  state_ = State::SPLASH;
  icons_started_ = false;
  remote_icons_.reload("");  // a start downloads every icon again
  // The declared settings: the kept value, or the YAML's, handed to their extension and published.
  for (DeclaredSetting &setting : settings_) {
    std::string kept;
    if (settings_store_ != nullptr && settings_store_->load(setting.extension, setting.key, setting.version, kept))
      setting.value = kept;
    Extension *found = extension(setting.extension);
    if (found == nullptr)
      continue;
    found->on_control(setting.key, setting.value);
    if (extension_publisher_)
      extension_publisher_(setting.extension, setting.key, setting.value);
  }
  // The setup assistants' kept results (none on a mirror: a result acts before what it receives)
  for (const auto &made : extensions_) {
    SetupProcedure *procedure = made->setup();
    if (procedure != nullptr && !procedure->info().results.empty()) {
      use_setup_(made->name(), *procedure);
      publish_setup_state_(made->name());
    }
  }
}

Rng Controller::scene_rng_(const char *scene, uint32_t since) const {
  uint32_t h = fnv1a(kFnvOffset, &config_.seed, sizeof(config_.seed));
  h = fnv1a(h, scene, std::char_traits<char>::length(scene));
  const uint32_t origin = since - seed_shift_;  // unchanged by a time jump (seed_shift_)
  h = fnv1a(h, &origin, sizeof(origin));
  return Rng(h ? h : 1);
}

void Controller::publish_(const char *key, const std::string &value) {
  if (listener_)
    listener_(key, value);
}

void Controller::emit_(EventKind kind, const std::string &name, int value) {
  if (mirror_)
    return;
  const Event event{kind, name, value, change_step_()};  // a call between two steps: the next one
  for (const EventListener &listener : event_listeners_)
    listener(event);
}

std::string Controller::timed() const { return effects_mode_() ? effect() : "mode:" + mode_; }

std::string Controller::effect() const {
  return effect_ && effect_index_ >= 0 ? effects_[effect_index_].name : std::string(kNoEffect);
}

// ---- lifecycle

void Controller::set_state_(State state) {
  if (state == state_ && started_)
    return;
  state_ = state;
  state_since_ = change_step_();
  changed_();
  start_screen_();
  publish_("state", state_name(state));
}

void Controller::start_screen_() {
  stateful_screen_.reset();
  canvas_.clear();  // a screen starts from black, whatever was shown before
  if (state_ != State::SPLASH && state_ != State::WAITING)
    return;
  const Slot slot = state_ == State::WAITING ? Slot::WAITING : Slot::SPLASH;
  const Configured &configured = screen_types_[size_t(slot)];
  screen_rng_ = scene_rng_(slot_name(slot), state_since_);
  stateful_screen_ = registry_.screens().make(configured.type, configured.params, registry_);
  if (stateful_screen_)
    stateful_screen_->start(canvas_, screen_rng_);
}

// Stateless screens (OTA, stream, offline): a generator of their own at each step, so that what they draw depends
// on the step only.
void Controller::render_slot_(Slot slot, Canvas &canvas, uint64_t now_ms, const char *status) {
  Screen *screen = screens_[size_t(slot)].get();
  if (screen == nullptr) {
    canvas.clear();
    return;
  }
  Rng rng = scene_rng_(slot_name(slot), step_);
  ScreenContext ctx{now_ms, kStepMs, clock_, rng, status};
  if (slot == Slot::OTA)
    ctx.progress = ota_progress_;
  screen->render(canvas, ctx);
}

void Controller::tick(uint32_t step) {
  advance_(step);
  if (offline_)
    render_slot_(Slot::OFFLINE, offline_canvas_, step_ms_(), offline_since_.c_str());
}

void Controller::advance_(uint32_t step) {
  if (!started_) {
    step_ = step - 1;
    if (!mirror_) {
      // Before started_: set_state_ ignores the state it is already in once started.
      set_state_(config_.splash ? State::SPLASH : State::WAITING);
      started_ = true;
      run_step_(step);
      publish_display_();
      return;
    }
    started_ = true;
  }
  if (mirror_) {
    mirror_tick_(step);
    return;
  }
  uint32_t gap = step - step_;
  if (gap == 0 || uint32_t(step_ - step) < kMaxStepsBack)  // same step, or a little in the past: nothing to do
    return;
  if (gap > kMaxStepsPerTick) {
    // Time jump (clock set, device stalled): the scenes go on where they were, with the same generators.
    const uint32_t shift = gap - 1;
    seed_shift_ += shift;
    state_since_ += shift;
    effect_since_ += shift;
    current_.since_step += shift;
    changed_at_ += shift;
    step_ += shift;
    gap = 1;
  }
  for (uint32_t i = 0; i < gap; i++)
    run_step_(step_ + 1);
  publish_display_();
}

// Effects run on every step of the effects mode, under a notification too: the device and its mirrors then
// share the same effect state whatever was on screen.
void Controller::advance_effect_() {
  if (!effect_ || !effects_mode_() || (state_ != State::MAIN && state_ != State::NOTIFY))
    return;
  const uint32_t start = timing_clock_ != nullptr ? timing_clock_() : 0;
  const EffectContext ctx{elapsed_ms_(effect_since_), kStepMs, effect_rng_, present_, sensed_};
  const CapabilityMask missing = effect_capabilities_.required & ~present_;
  if (missing != 0)
    effect_->render_unavailable(effect_canvas_, ctx, missing);
  else
    effect_->draw_step(effect_canvas_, ctx);
  if (timing_clock_ != nullptr)
    add_timing_(timing_clock_() - start);
}

void Controller::add_timing_(uint32_t us) {
  timing_.renders++;
  timing_.total_us += us;
  timing_.max_us = std::max(timing_.max_us, us);
}

// The capabilities' presence and values, as the platform last gave them, taken for this step, and the extensions'
// rules (extension.h): their requests applied in a fixed order (limits, darkness, events, actions). A change of
// presence that concerns the running effect restarts it here: its state then never depends on when a capability came
// or went, and a mirror replays it from this step with the presence the display state gives.
void Controller::set_sensed(const Sensed &values) {
  sensed_raw_next_ = quantize(values);
  Sensed corrected = values;
  for (const auto &made : extensions_)
    made->correct(corrected);
  sensed_next_ = quantize(corrected);
}

void Controller::raw_peak(const std::string &key, float value) {
  float &peak = peaks_next_[key];
  if (value > peak)
    peak = value;
}

void Controller::advance_capabilities_() {
  sensed_ = sensed_next_;
  sensed_raw_ = sensed_raw_next_;
  peaks_.swap(peaks_next_);
  peaks_next_.clear();
  const CapabilityMask present = present_next_ & config_.capabilities;
  if (!extensions_.empty()) {
    const StepContext context = step_context_(present);
    // The setup assistant's measures, from the same snapshot as the rules
    if (SetupProcedure *procedure = setup_procedure_(setup_extension_))
      procedure->on_step(setup_step_, context, setup_live_);
    StepRequests requests;
    for (const auto &made : extensions_)
      made->on_step(context, requests);
    if (requests.brightness_limit != rule_limit_ || requests.off != rule_off_) {
      rule_limit_ = requests.brightness_limit;
      rule_off_ = requests.off;
      update_brightness_();
    }
    for (const auto &event : requests.events)
      emit_(event.first, event.second);
    for (StepAction action : requests.actions)
      if (action == StepAction::NEXT_EFFECT)
        step_effect_(1);
  }
  if (present == present_)
    return;
  const CapabilityMask changed = present ^ present_;
  present_ = present;
  changed_();
  const EffectCapabilities &uses = effect_capabilities_;
  if (effect_ && (changed & (uses.required | uses.optional)) != 0)
    start_effect_at_(effect_index_, step_);
}

StepContext Controller::step_context_(CapabilityMask present) const {
  StepContext context;
  context.step = step_;
  context.present = present;
  context.was_present = present_;
  context.sensed = sensed_;
  context.raw = sensed_raw_;
  context.peaks = mirror_ ? nullptr : &peaks_;
  context.clock = clock_;
  context.display_on = display_on_;
  if (effect_ && effects_mode_())
    context.effect_uses = effect_capabilities_.required | effect_capabilities_.optional;
  return context;
}

const Params &Controller::extension_params_(const std::string &name) const {
  static const Params kNone;
  const auto found = config_.extension_params.find(name);
  return found == config_.extension_params.end() ? kNone : found->second;
}

bool Controller::add_remote_icon(const std::string &name, const std::string &url, const Params &params) {
  const long size = param_int(params, "size", 0);
  if (size <= 0 || size > 256 ||
      !remote_icons_.add(name, url, uint16_t(size), param_text(params, "mode"), param_text(params, "reload_key")))
    return false;
  icon_reload_keys_ = remote_icons_.reload_keys();
  return true;
}

std::vector<IconRequest> Controller::icon_requests(IconWhere where) {
  for (IconRequest &request : remote_icons_.requests())
    icon_requests_.push_back(std::move(request));
  std::vector<IconRequest> out, kept;
  for (IconRequest &request : icon_requests_) {
    const bool local = icon_kept(request.url);
    if (where == IconWhere::ANY || (where == IconWhere::KEPT) == local)
      out.push_back(std::move(request));
    else
      kept.push_back(std::move(request));
  }
  icon_requests_ = std::move(kept);
  return out;
}

std::vector<IconRequest> Controller::network_icon_requests(const std::function<std::string()> &home_assistant) {
  std::vector<IconRequest> requests;
  requests.swap(waiting_icons_);
  for (IconRequest &request : icon_requests(IconWhere::NETWORK)) {
    auto same = std::find_if(requests.begin(), requests.end(),
                             [&](const IconRequest &waiting) { return waiting.name == request.name; });
    if (same != requests.end())
      *same = std::move(request);  // a newer one replaces it
    else
      requests.push_back(std::move(request));
  }
  std::vector<IconRequest> out;
  std::string base;
  bool asked = false;
  for (IconRequest &request : requests) {
    if (relative_to_home_assistant(request.url)) {
      if (!asked) {
        base = home_assistant();
        asked = true;
      }
      if (base.empty()) {  // Home Assistant not connected: it waits
        waiting_icons_.push_back(std::move(request));
        continue;
      }
    }
    out.push_back(std::move(request));
  }
  return out;
}

void Controller::advance_icons_() {
  // The pictures of the mode shown, from its inputs (a player's cover): a new request when one changes.
  if (state_ == State::MAIN) {
    if (const Mode *mode = current_mode_()) {
      picture_wants_.clear();
      mode->pictures(inputs_, picture_wants_);
      for (const PictureWant &want : picture_wants_)
        remote_icons_.want_picture(want);
    }
  }
  if (remote_icons_.size() == 0)
    return;
  if (state_ != State::MAIN)
    return;  // the start asks for every icon (declaration, setup()): the first mode shown is not an entry
  if (!icons_started_) {
    icons_started_ = true;
    icons_mode_ = mode_;
    return;
  }
  if (mode_ != icons_mode_) {
    icons_mode_ = mode_;
    remote_icons_.reload(mode_);
  }
  for (const auto &reload : icon_reload_keys_) {
    uint32_t changed = 0;
    if (inputs_.previous(reload.first) == nullptr || !inputs_.changed_step(reload.first, changed))
      continue;  // nothing, or its first value
    auto seen = icon_reload_seen_.find(reload.first);
    if (seen != icon_reload_seen_.end() && seen->second == changed)
      continue;
    icon_reload_seen_[reload.first] = changed;
    remote_icons_.reload(reload.second);
  }
}

void Controller::run_step_(uint32_t step) {
  step_ = step;
  in_step_ = true;
  advance_icons_();
  if (!mirror_) {
    // The waiting screen tells whether the time is there (render_state_): a mirror learns it from the display state,
    // with the offset from UTC of the time shown (a new one at a change of summer time).
    if (clock_.valid != clock_published_ || (clock_.valid && clock_.utc_offset_min != utc_offset_published_)) {
      clock_published_ = clock_.valid;
      if (clock_.valid)
        utc_offset_published_ = clock_.utc_offset_min;
      changed_();
    }
    advance_capabilities_();
    advance_lifecycle_();
    advance_stream_();
  }
  advance_effect_();
  if (live_recorder_ && live_followable())
    live_recorder_(step_, sensed_, effect_capabilities_.live & present_);
  render_state_();
  in_step_ = false;
}

// Stream mode (see controller.h): entered and left with the sources, decided at this step and published with the
// display state, so that the mirrors draw the same screen from the same step.
void Controller::advance_stream_() {
  arbiter_.expire(now_ms_());  // each step: a source gone without its end packet stays gone when the clock wraps
  const bool live = arbiter_.live(now_ms_());
  if (stream_muted_ && !live)
    stream_muted_ = false;  // the ignored stream has ended
  const bool in_stream = mode_ == kStreamMode || pending_mode_ == kStreamMode;
  if (live && !stream_muted_ && !in_stream) {
    mode_before_stream_ = mode_.empty() ? pending_mode_ : mode_;
    enter_mode_(kStreamMode);
  } else if (!live && !stream_held_ && in_stream) {
    leave_stream_();
  }
  if (mode_ == kStreamMode && live != published_live_) {
    published_live_ = live;
    changed_();
  }
}

void Controller::leave_stream_() {
  stream_held_ = false;
  const std::string mode =
      mode_before_stream_.empty() || mode_before_stream_ == kStreamMode ? default_mode_() : mode_before_stream_;
  if (pending_mode_ == kStreamMode)
    pending_mode_ = mode;  // still starting: the mode asked before the stream
  else
    enter_mode_(mode);
}

bool Controller::e131(const uint8_t *packet, size_t length) {
  if (mirror_)
    return false;
  E131Data data;
  if (!parse_e131(packet, length, data))
    return false;
  const bool was_live = arbiter_.live(now_ms_());
  const E131Decision decision = arbiter_.decide(data, now_ms_());
  if (decision == E131Decision::kIgnore)
    return false;
  if (!was_live)  // a new stream starts from black: nothing of the last one where it sends nothing
    std::fill(stream_rgb_.begin(), stream_rgb_.end(), 0);
  if (!apply_e131_rgb(data, config_.e131_universe, stream_rgb_.data(), int(config_.width) * config_.height,
                      decision == E131Decision::kTakeOver))
    return false;
  e131_packets_++;
  return true;
}

// Lifecycle changes decided at this step, applied before drawing it (see display_state()).
void Controller::advance_lifecycle_() {
  const uint64_t elapsed = elapsed_ms_(state_since_);
  switch (state_) {
    case State::SPLASH:
      // Played whole, then the wait if the time (Wi-Fi, Home Assistant) is not there yet.
      if (!stateful_screen_ || elapsed >= stateful_screen_->duration_ms()) {
        if (clock_.valid) {
          set_state_(State::MAIN);
          enter_mode_(start_mode_());
        } else {
          set_state_(State::WAITING);
        }
      }
      break;
    case State::WAITING:
      // The clock is the last thing the start waits for; without a splash before it, the wait lasts a little at least.
      if (clock_.valid && (config_.splash || elapsed >= config_.waiting_min_ms)) {
        set_state_(State::MAIN);
        enter_mode_(start_mode_());
      }
      break;
    case State::MAIN:
      if (!queue_.empty()) {
        set_state_(State::NOTIFY);
        show_next_notification_();
      }
      break;
    case State::NOTIFY:
      if (notification_done_) {
        if (queue_.empty())
          set_state_(State::MAIN);
        else
          show_next_notification_();
      }
      break;
    default:
      break;
  }
}

void Controller::render_state_() {
  const uint64_t elapsed = elapsed_ms_(state_since_);
  switch (state_) {
    case State::SPLASH:
    case State::WAITING:
      if (stateful_screen_) {
        const bool synced = mirror_ ? clock_published_ : clock_.valid;  // the device's, for a mirror
        const char *status = state_ == State::SPLASH ? "" : synced ? "STARTING" : "SYNCING TIME";
        const ScreenContext ctx{elapsed, kStepMs, clock_, screen_rng_, status};
        stateful_screen_->render(canvas_, ctx);
      }
      break;
    case State::MAIN:
      if (setup_extension_.empty())
        render_mode_();
      else
        render_setup_();
      break;
    case State::NOTIFY:
      notification_done_ = !render_notification_();  // a blank frame at its end
      break;
    case State::OTA:
      render_slot_(Slot::OTA, canvas_, step_ms_(), ota_status_);
      break;
    case State::SHUTDOWN:
      canvas_.clear();
      break;
  }
}

void Controller::on_ota_resume() {
  if (state_ != State::OTA)
    return;
  set_state_(State::MAIN);
  if (mode_.empty())  // the OTA came during the splash or the wait
    enter_mode_(start_mode_());
}

std::string Controller::start_mode_() {
  std::string mode = pending_mode_.empty() ? default_mode_() : pending_mode_;
  pending_mode_.clear();
  return mode;
}

void Controller::render_mode_() {
  const uint64_t now_ms = step_ms_();
  if (mode_ == kStreamMode) {
    if (!published_live_)
      render_slot_(Slot::STREAM_WAITING, canvas_, now_ms, "");
    else if (mirror_)
      render_slot_(Slot::STREAM_REMOTE, canvas_, now_ms, "");  // the frames come from outside: the relay brings them
    else
      std::memcpy(canvas_.data(), stream_rgb_.data(), stream_rgb_.size());
    return;
  }
  if (effects_mode_()) {
    if (effect_)
      std::memcpy(canvas_.data(), effect_canvas_.data(), size_t(canvas_.width()) * canvas_.height() * 3);
    else
      canvas_.clear();
    return;
  }
  Mode *mode = current_mode_();
  if (mode == nullptr) {
    canvas_.clear();
    return;
  }
  // From black at every step, whatever the mode drew before: a mirror that joins late draws the same.
  canvas_.clear();
  Rng rng = scene_rng_(mode->name().c_str(), step_);
  const ModeContext ctx{now_ms, kStepMs, clock_, inputs_, rng, &item_choice_, &remote_icons_};
  const uint32_t start = timing_clock_ != nullptr ? timing_clock_() : 0;
  mode->render(canvas_, ctx);
  if (timing_clock_ != nullptr)
    add_timing_(timing_clock_() - start);
  if (!mirror_)
    publish_item_();
}

// ---- items (a mode shown item by item: decision 5 of the tiles mode)

namespace {
std::string service_arg(const ServiceArgs &args, const char *name);
}  // namespace

int Controller::shown_item_() {
  Mode *mode = state_ == State::MAIN ? current_mode_() : nullptr;
  return mode == nullptr ? -1 : mode->shown_item(step_ms_(), inputs_, item_choice_);
}

void Controller::publish_item_() {
  Mode *mode = current_mode_();
  const int shown = shown_item_();
  std::string name;
  if (mode != nullptr && shown >= 0) {
    const std::vector<std::string> names = mode->item_names();
    if (size_t(shown) < names.size())
      name = names[size_t(shown)];
  }
  if (name != published_item_) {
    published_item_ = name;
    publish_("item", name);
  }
}

void Controller::choose_item_(int item, bool rotate, bool entered) {
  ItemChoice choice;
  choice.from = entered ? -1 : shown_item_();  // a mode just entered: no transition from an item never shown
  choice.item = item;
  choice.since_step = change_step_();
  choice.rotate = rotate;
  if (choice != item_choice_) {
    item_choice_ = choice;
    changed_();
  }
}

bool Controller::service_item_(const ServiceArgs &args) {
  const std::string name = service_arg(args, "name");
  // The current mode's item of that name, or the first mode's that has one: entered
  int found_mode = -1, found_item = -1;
  for (int pass = 0; pass < 2 && found_mode < 0; pass++)
    for (size_t m = 0; m < modes_.size() && found_mode < 0; m++) {
      if ((pass == 0) != (modes_[m]->name() == mode_))
        continue;
      const std::vector<std::string> names = modes_[m]->item_names();
      for (size_t i = 0; i < names.size(); i++)
        if (names[i] == name) {
          found_mode = int(m);
          found_item = int(i);
          break;
        }
    }
  if (found_mode < 0)
    return false;
  const bool enter = modes_[size_t(found_mode)]->name() != mode_;
  if (enter)
    enter_mode_(modes_[size_t(found_mode)]->name());
  choose_item_(found_item, item_rotation_, enter);
  return true;
}

bool Controller::step_item_(int step) {
  Mode *mode = state_ == State::MAIN ? current_mode_() : nullptr;
  if (mode == nullptr)
    return false;
  const int item = mode->step_item(shown_item_(), step, inputs_);
  if (item < 0)
    return false;
  choose_item_(item, item_rotation_, false);
  return true;
}

bool Controller::service_item_next_(const ServiceArgs &) { return step_item_(1); }
bool Controller::service_item_prev_(const ServiceArgs &) { return step_item_(-1); }

bool Controller::service_item_rotation_(const ServiceArgs &args) {
  const std::string on = service_arg(args, "on");
  item_rotation_ = !(on == "false" || on == "0");
  if (published_rotation_ != int(item_rotation_)) {
    published_rotation_ = int(item_rotation_);
    publish_("item_rotation", item_rotation_ ? "true" : "false");  // at once: Home Assistant's switch follows
  }
  if (item_choice_.rotate == item_rotation_)
    return true;
  // The item shown now stays (rotation off), or starts the rotation again from now (on)
  const int shown = shown_item_();
  if (shown < 0) {
    item_choice_.rotate = item_rotation_;
    changed_();
    return true;
  }
  ItemChoice choice;
  choice.item = shown;
  choice.from = shown;
  choice.since_step = change_step_();
  choice.rotate = item_rotation_;
  item_choice_ = choice;
  changed_();
  return true;
}

bool Controller::render_notification_() {
  if (!notification_screen_)
    return false;
  Rng rng = scene_rng_(kNotificationSlot, step_);
  const ScreenContext ctx{elapsed_ms_(current_.since_step), kStepMs, clock_, rng, ""};
  return notification_screen_->render(canvas_, current_, ctx);
}

float Controller::estimated_power_w() {
  if (config_.full_white_watts <= 0)
    return 0;
  if (power_table_gamma_ != config_.power_gamma) {  // once: the light of each channel value after the driver's gamma
    power_table_gamma_ = config_.power_gamma;
    for (int v = 0; v < 256; v++)
      power_table_[v] = uint16_t(std::lround(std::pow(v / 255.0, double(config_.power_gamma)) * 65535));
  }
  const uint8_t *p = canvas_.data();
  const size_t count = size_t(canvas_.width()) * canvas_.height() * 3;
  uint64_t sum = 0;
  for (size_t i = 0; i < count; i++)
    sum += power_table_[p[i]];
  const float level = std::pow(brightness_ / 255.0f, config_.power_gamma);  // the core's brightness, before the gamma too
  const float watts = config_.full_white_watts * (float(sum) / (65535.0f * float(count))) * level;
  return config_.max_watts > 0 && watts > config_.max_watts ? config_.max_watts : watts;  // the driver's cap
}

void Controller::enter_mode_(const std::string &name) {
  if (name != kStreamMode && mode_index_(name) < 0)
    return;
  // Another mode during a stream: the stream mode is left, and the stream ignored until it ends.
  if (name != kStreamMode && (mode_ == kStreamMode || pending_mode_ == kStreamMode)) {
    stream_held_ = false;
    stream_muted_ = arbiter_.live(now_ms_());
  }
  if (state_ == State::SPLASH || state_ == State::WAITING) {
    pending_mode_ = name;  // the end of the start would replace it with the default mode
    return;
  }
  // Entering the effects mode restarts the effect: its state never depends on what happened before.
  const bool restart = !effects_mode_() && (!effect_ || effect_since_ != change_step_());
  mode_ = name;
  // A mode entered shows its items from the epoch; with the rotation off, the one it shows now stays
  item_choice_ = ItemChoice();
  if (!item_rotation_) {
    const int shown = shown_item_();
    if (shown >= 0) {
      item_choice_.item = item_choice_.from = shown;
      item_choice_.since_step = change_step_();
    }
    item_choice_.rotate = false;
  }
  changed_();
  publish_("mode", mode_);
  emit_(EventKind::MODE, mode_);
  if (effects_mode_() && (restart || !effect_))
    start_effect_(effect_index_ >= 0 ? effect_index_ : last_effect_index_);
  publish_("effect", effect());
}

void Controller::start_effect_(int index) { start_effect_at_(index, change_step_()); }

void Controller::start_effect_at_(int index, uint32_t since_step) {
  if (effects_.empty())
    return;
  index = (index % int(effects_.size()) + int(effects_.size())) % int(effects_.size());
  effect_ = registry_.effects().make(effects_[index].type, effects_[index].params, registry_);
  effect_capabilities_ = effect_ ? effect_->capabilities() : EffectCapabilities();
  live_following_ = false;  // a mirror follows a live effect from a snapshot of this very start
  effect_index_ = effect_ ? index : -1;
  changed_();
  if (effect_) {
    last_effect_index_ = index;
    effect_since_ = since_step;
    effect_rng_ = scene_rng_(effects_[index].name.c_str(), since_step);
    effect_canvas_.clear();
    effect_->start(effect_canvas_, effect_rng_);
  }
  publish_("effect", effect());
}

void Controller::stop_effect_() {
  changed_();
  live_following_ = false;
  effect_.reset();
  effect_capabilities_ = EffectCapabilities();
  effect_index_ = -1;
  publish_("effect", effect());
}

void Controller::push_notification_(int type, const std::string &text, uint32_t timeout_ms) {
  if (queue_.size() >= kMaxQueue)
    queue_.pop_front();
  Notification notification;
  notification.type = type;
  notification.text = cut_utf8(text, kMaxNotificationBytes);
  notification.timeout_ms = timeout_ms;
  queue_.push_back(notification);
}

void Controller::show_next_notification_() {
  current_ = queue_.front();
  queue_.pop_front();
  current_.since_step = change_step_();
  notification_done_ = false;
  changed_();
  int index = -1;
  for (size_t i = 0; i < kNotificationTypeCount; i++)
    if (kNotificationTypeValues[i] == current_.type)
      index = int(i);
  if (index < 0)
    return;
  emit_(EventKind::NOTIFICATION, kNotificationTypeNames[index], current_.type);
  // An extension's rule (the speaker capability's): this type sounds
  const StepContext context = step_context_(present_);
  for (const auto &made : extensions_)
    if (made->sounds(size_t(index), context)) {
      emit_(EventKind::SOUND, kNotificationTypeNames[index], current_.type);
      break;
    }
}

// ---- display state and mirror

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
  s.setup_extension = setup_extension_;
  s.setup_step = setup_step_;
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
  if (pending_.size() >= kMaxQueue)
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
  setup_extension_ = d.setup_extension;
  setup_step_ = d.setup_step;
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

namespace {
std::string service_arg(const ServiceArgs &args, const char *name) {
  auto it = args.find(name);
  return it == args.end() ? std::string() : it->second;
}
}  // namespace

// One handler per service the core declares (CORE_SERVICES of components/zilloscope/__init__.py), by the same name, in
// the same order: tests/tools/test_core_tables.py checks both lists match.
const Controller::ServiceHandler Controller::kServiceHandlers[] = {
    {"mode", &Controller::service_mode_},
    {"mode_next", &Controller::service_mode_next_},
    {"mode_prev", &Controller::service_mode_prev_},
    {"start_effect", &Controller::service_start_effect_},
    {"stop_effect", &Controller::service_stop_effect_},
    {"next_effect", &Controller::service_next_effect_},
    {"previous_effect", &Controller::service_previous_effect_},
    {"notify", &Controller::service_notify_},
    {"notify_timed", &Controller::service_notify_timed_},
    {"start_stream", &Controller::service_start_stream_},
    {"stop_stream", &Controller::service_stop_stream_},
    {"item", &Controller::service_item_},
    {"item_next", &Controller::service_item_next_},
    {"item_prev", &Controller::service_item_prev_},
    {"item_rotation", &Controller::service_item_rotation_},
};

bool Controller::handles(const std::string &service) {
  for (const ServiceHandler &handler : kServiceHandlers)
    if (service == handler.name)
      return true;
  return false;
}

bool Controller::call(const std::string &service, const ServiceArgs &args) {
  if (mirror_)
    return false;
  for (const ServiceHandler &handler : kServiceHandlers)
    if (service == handler.name)
      return (this->*handler.handle)(args);
  return false;
}

bool Controller::service_mode_(const ServiceArgs &args) {
  const std::string name = service_arg(args, "name");
  if (mode_index_(name) < 0)
    return false;
  enter_mode_(name);
  return true;
}

bool Controller::step_mode_(int step) {
  const int count = int(modes_.size());
  if (count == 0)
    return false;
  const int current = std::max(0, mode_index_(mode_));
  enter_mode_(modes_[(current + step + count) % count]->name());
  return true;
}

bool Controller::service_mode_next_(const ServiceArgs &) { return step_mode_(1); }
bool Controller::service_mode_prev_(const ServiceArgs &) { return step_mode_(-1); }

bool Controller::service_start_effect_(const ServiceArgs &args) {
  const std::string name = service_arg(args, "name");
  const Mode *effects_mode = find_mode_of_type(kEffectsModeType);  // the first one, as everywhere else
  if (effects_mode == nullptr)
    return false;
  for (size_t i = 0; i < effects_.size(); i++)
    if (effects_[i].name == name) {
      start_effect_(int(i));
      enter_mode_(effects_mode->name());
      return true;
    }
  return false;
}

bool Controller::service_stop_effect_(const ServiceArgs &) {
  stop_effect_();
  return true;
}

bool Controller::step_effect_(int step) {
  if (!effects_mode_())
    return false;
  const int current = effect_index_ >= 0 ? effect_index_ : last_effect_index_;
  start_effect_(current + step);
  return true;
}

bool Controller::service_next_effect_(const ServiceArgs &) { return step_effect_(1); }
bool Controller::service_previous_effect_(const ServiceArgs &) { return step_effect_(-1); }

bool Controller::notify_(const ServiceArgs &args, uint32_t timeout_s) {
  const std::string content = service_arg(args, "content");
  if (content.empty())
    return false;
  // A type Home Assistant does not list is shown as info (the screens draw only those).
  int type = std::atoi(service_arg(args, "type").c_str());
  bool known = false;
  for (int value : kNotificationTypeValues)
    known = known || type == value;
  if (!known)
    type = kNotificationTypeValues[0];
  push_notification_(type, content, timeout_s * 1000);
  return true;
}

bool Controller::service_notify_(const ServiceArgs &args) { return notify_(args, 0); }

bool Controller::service_notify_timed_(const ServiceArgs &args) {
  // At most 49 days, the longest a timeout in milliseconds holds (it wrapped to a short one before).
  const long timeout_s = std::atol(service_arg(args, "timeout").c_str());
  return notify_(args, timeout_s > 0 ? uint32_t(std::min<long>(timeout_s, long(UINT32_MAX / 1000))) : 0);
}

bool Controller::service_start_stream_(const ServiceArgs &) {
  stream_held_ = true;
  stream_muted_ = false;
  if (mode_ != kStreamMode && pending_mode_ != kStreamMode) {
    mode_before_stream_ = mode_.empty() ? pending_mode_ : mode_;
    enter_mode_(kStreamMode);
  }
  return true;
}

bool Controller::service_stop_stream_(const ServiceArgs &) {
  if (mode_ == kStreamMode || pending_mode_ == kStreamMode) {
    const bool live = arbiter_.live(now_ms_());
    leave_stream_();
    stream_muted_ = live;
  } else if (arbiter_.live(now_ms_())) {
    stream_muted_ = true;
  }
  return true;
}

}  // namespace zilloscope
