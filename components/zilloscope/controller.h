#pragma once
// Display controller of the zilloscope core, shared by the ESPHome firmware, the web simulator and the mirrors (Home
// Assistant card, simulator page): lifecycle (splash, waiting, modes, notifications), services and rendering into a
// canvas. No platform dependency: time, inputs and commands come in through its methods, the platform reads the
// canvas. It knows no screen: modes, effects and screens are created by the registry (registry.h) from the device's
// configuration (add_mode, add_effect, set_screen), the same calls on the device, in the simulator and in the
// mirrors.
//
// Determinism: the controller advances in fixed steps (types.h, kStepMs) numbered from the epoch. Each scene
// (splash, waiting, effect) gets its own generator seeded from (config seed, scene name, start step). A mirror that
// receives the display state (display_state()) renders the same pixels as the device at the same step.
#include <functional>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../zilloscope_gfx/canvas.h"
#include "../zilloscope_gfx/rng.h"
#include "display_state.h"
#include "e131_arbiter.h"
#include "effect.h"
#include "inputs.h"
#include "mode.h"
#include "params.h"
#include "registry.h"
#include "remote_icons.h"
#include "screen.h"
#include "services.h"
#include "settings_store.h"
#include "setup_session.h"
#include "types.h"

namespace zilloscope {

// Where a value given to Controller::set_input comes from: Home Assistant (the binding's subscriptions, the
// simulator's API), or set by hand (the simulator page's fields). Only Home Assistant's become "unavailable" when it is
// gone (Controller::set_api_connected).
enum class InputOrigin : uint8_t { HOME_ASSISTANT, LOCAL };

class Controller {
 public:
  // Published values: "state", "mode", "effect" on change, "display" (encoded display state) and
  // "notification" (text of the shown notification) when they change; "item" (the item a mode shown item by item
  // shows, empty for none) and "item_rotation" ("true", "false") on change.
  using StateListener = std::function<void(const char *key, const std::string &value)>;

  // The registry must outlive the controller. The extensions the display compiles are created here (extension.h):
  // each enabled capability whose implementation is registered.
  Controller(const ControllerConfig &config, Registry &registry);
  // Its parts call back into it (the setup session): neither copied nor moved
  Controller(const Controller &) = delete;
  Controller &operator=(const Controller &) = delete;

  // An extension the controller created, by name; nullptr if the display does not compile it or nothing registered
  // its implementation (on the device, a capability enabled but not bound).
  Extension *extension(const std::string &name) const;
  const std::vector<std::unique_ptr<Extension>> &extensions() const { return extensions_; }
  // An extension without hardware the display compiles (its block in the shared YAML), before setup(). False if
  // nothing registered its implementation, or if it is there already.
  bool add_extension(const std::string &name);
  // Where every extension publishes its entities' states (extension.h), set by the platform.
  void set_extension_publisher(Extension::Publisher publisher);
  // Home Assistant set an extension's entity, or called one of its services: false if the extension is not there,
  // or (a service) not one of its own.
  bool extension_control(const std::string &extension, const std::string &key, const std::string &value);
  bool extension_service(const std::string &extension, const std::string &service, const ServiceArgs &args);
  // Declared settings (EX5; registry.py, Entity.setting): an extension's entity whose value is kept in `store`. Each
  // is declared before setup() with the value the YAML gives (initial) and its declaration's version; setup() hands
  // each extension its kept value (or the initial one) through on_control and publishes it; a new value Home
  // Assistant or the page sets (extension_control) is kept at once. Without a store: the initial values, not kept.
  void set_settings_store(SettingsStore *store) {
    settings_store_ = store;
    setup_.set_store(store);
  }
  void add_extension_setting(const std::string &extension, const std::string &key, const std::string &initial,
                             uint32_t version);
  // A declared setting's current value; nullptr if there is no such setting.
  const std::string *extension_setting(const std::string &extension, const std::string &key) const;

  // Setup assistants (setup.h; PLAN-CAPABILITIES, H14): one at a time, led from the page through these calls, on the
  // device and in the simulator (a mirror refuses them: it follows the display state). Each change applies from the
  // next step, like a service; the display shows the setup screen while one runs (its mode keeps running beneath).
  // The session itself: setup_session.h.
  // The extensions that have one, in their order; a procedure's description (nullptr without one).
  std::vector<std::string> setup_procedures() const;
  const SetupInfo *setup_info(const std::string &extension) const;
  // Starts one; false if there is no such procedure, if one runs already, or the display is not showing its modes.
  bool setup_begin(const std::string &extension);
  // A command of the running step (SetupControl's key; a button: "press"); false without a session.
  bool setup_command(const std::string &key, const std::string &value) { return !mirror_ && setup_.command(key, value); }
  // Goes on once the step's condition is met (SetupProcedure::ready): the next step, or after the last one, applies
  // (the result kept and handed to the extension). False without a session, or the condition not met.
  bool setup_next() { return !mirror_ && setup_.next(clock_); }
  // Ends the session without applying: the extension gets back the result kept before (or none).
  bool setup_cancel() { return !mirror_ && setup_.cancel(); }
  // Forgets the extension's kept result (the YAML's values again); false without such a procedure, or while it runs.
  bool setup_reset(const std::string &extension) { return !mirror_ && setup_.reset(extension); }
  // Whether a result of the extension's procedure is kept.
  bool setup_kept(const std::string &extension) const { return setup_.kept(extension); }
  // The values a procedure's extension uses while no result is kept (H15: a binding's calibration: option, in the
  // hardware YAML: they survive an erase of the flash), by key of its result; before setup().
  void add_setup_default(const std::string &extension, const std::string &key, const std::string &value) {
    setup_.add_default(extension, key, value);
  }
  // Where a procedure's result comes from, as its extension's setup_state entity says: "set YYYY-MM-DD" (applied
  // that day; "set" without the time then), "from YAML" (nothing kept, calibration: given) or "not set". Published
  // at setup() and after each apply and reset.
  std::string setup_state(const std::string &extension) const { return setup_.state(extension); }
  // The result in use: the one kept, else the YAML's calibration (what a calibration: line in the hardware YAML would
  // keep after an erase of the flash).
  SetupValues setup_values(const std::string &extension) const { return setup_.values(extension); }
  // The session: its extension (empty without one), its step from 0, whether the step's condition is met, the live
  // values of the last step.
  const std::string &setup_extension() const { return setup_.extension(); }
  uint32_t setup_step() const { return setup_.step(); }
  bool setup_ready() const { return setup_.ready(); }
  const SetupValues &setup_live() const { return setup_.live(); }

  // Configuration, before setup(). False if the slot, the type or the name is unknown or already taken (the ESPHome
  // schema refuses such a configuration first). The first mode added is the default one unless
  // config.default_mode names another.
  bool set_screen(const std::string &slot, const std::string &type, const Params &params);
  bool add_mode(const std::string &name, const std::string &type, const Params &params);
  bool add_effect(const std::string &name, const std::string &type, const Params &params);
  // Test bench of the simulator page (never called on the device): a definition changed while running, the same
  // call on the simulated device and on its mirrors. set_screen may also be called at any time (splash and waiting
  // take it at their next start). An effect is replaced, or added; the running one restarts with it (on the
  // device side: a mirror waits for the display state that restarts it). A mode is replaced (its view and options).
  bool redefine_effect(const std::string &name, const std::string &type, const Params &params);
  bool redefine_mode(const std::string &name, const std::string &type, const Params &params);
  // An icon to download (remote_icons.h), registered under `name` for the types to find: declared before the modes
  // that show it, a call of the configuration as the others (registry.configuration). Params: "size", "mode" (that
  // shows it: entering it reloads it), "reload_key" (an input that reloads it when it changes; absent: none).
  bool add_remote_icon(const std::string &name, const std::string &url, const Params &params);
  // What the platform fetches (each request given once: those of `where`, the others kept for whoever takes them), and
  // what it hands back (remote_icons.h).
  std::vector<IconRequest> icon_requests(IconWhere where = IconWhere::ANY);
  // What the device or the simulator downloads now (the network's requests): one relative to Home Assistant only once
  // `home_assistant()` is not empty (asked once a call, only when one needs it), the caller putting that address
  // before it; until then (Home Assistant not connected) it waits, and a newer request of the same name replaces it.
  std::vector<IconRequest> network_icon_requests(const std::function<std::string()> &home_assistant);
  // Fetches again the icons of that address (a file the display keeps, sent anew).
  void reload_icon_url(const std::string &url) { remote_icons_.reload_url(url); }
  ImageResult icon_bytes(const std::string &name, uint32_t generation, const uint8_t *data, size_t size,
                         const std::string &etag = std::string()) {
    return remote_icons_.deliver(name, generation, data, size, etag);
  }
  ImageResult picture_decoded(const std::string &name, uint32_t generation, ImageResult result, Picture &&picture,
                              const std::string &etag = std::string()) {
    return remote_icons_.decoded(name, generation, result, std::move(picture), etag);
  }
  void icon_not_modified(const std::string &name, uint32_t generation) { remote_icons_.not_modified(name, generation); }
  void icon_failed(const std::string &name, uint32_t generation) { remote_icons_.failed(name, generation); }
  const RemoteIcons &remote_icons() const { return remote_icons_; }
  // Every slot has a screen and there is a mode: the controller can run (it draws nothing otherwise).
  bool ready() const;
  // The Home Assistant values the modes read (the binding subscribes to them).
  std::vector<InputSpec> inputs() const;

  void setup();
  // Advances to `step` (types.h) and renders it. Missed steps are run one by one, up to kMaxCatchUpSteps;
  // beyond (a time jump), the scenes are shifted so that they go on where they were.
  void tick(uint32_t step);

  void set_time(const WallClock &clock) { clock_ = clock; }
  // A Home Assistant value, received now: its change dates from the step it applies from (inputs.h keeps the value
  // before it and that step, for the animations of a change). A value set by hand (InputOrigin::LOCAL) is the same,
  // but stays when Home Assistant is gone.
  void set_input(const std::string &key, const std::string &value,
                 InputOrigin origin = InputOrigin::HOME_ASSISTANT) {
    if (origin == InputOrigin::HOME_ASSISTANT)
      ha_keys_.insert(key);
    else
      ha_keys_.erase(key);
    store_input_(key, value);
  }
  // Whether a client of the API (Home Assistant) is connected, as the platform last said; the controller takes it at
  // the start of the next step. Without one for config.ha_grace_ms (from the start, or from the step it left), every
  // value Home Assistant gave becomes "unavailable" at one step, as if Home Assistant had sent it: the modes show what
  // they show without their data. Home Assistant, back, sends its states again. A client back within the delay changes
  // nothing. A mirror ignores it: it gets its values from Home Assistant, or from the device.
  void set_api_connected(bool connected) { api_connected_next_ = connected; }
  bool api_connected() const { return api_connected_; }
  // Home Assistant's values are "unavailable" (gone for longer than the delay), until a client connects again.
  bool ha_expired() const { return ha_expired_; }
  // Brightness as Home Assistant sets it, a percentage of config.max_brightness, and the display power.
  // brightness() is what the panels get, 0 when off or at 0 %. The mirrors only tell lit (> 0) from dark (0).
  void set_brightness_percent(float percent);
  // The display's power as Home Assistant sets it. Switched on, it also ends the darkness an extension's rule asked
  // for (extension.h, on_display_power: its count starts again); switched off, it stays off whatever the rules ask.
  void set_display_on(bool on);
  // Dark by an extension's rule (extension.h, StepRequests::off: the presence capability's when nobody is there), the
  // power switch left on.
  bool rule_off() const { return rule_off_; }
  // Capabilities (capabilities.h): the platform tells whether each enabled one is present, and gives their values; the
  // controller takes both at the start of the next step (a mirror gets the presence from the display state, and no
  // values: the effects that draw them are not mirrored). A capability the YAML does not enable is never present.
  void set_capability_present(Capability capability, bool present) {
    if (present)
      present_next_ |= capability_bit(capability);
    else
      present_next_ &= ~capability_bit(capability);
  }
  // The values, corrected by the extensions (Extension::correct), then rounded; the raw ones are kept for the setup
  // assistants (StepContext::raw).
  void set_sensed(const Sensed &values);
  // A peak the platform measures faster than the steps (StepContext::peaks: "motion.jolt"), the strongest since the
  // step before, for the setup assistants.
  void raw_peak(const std::string &key, float value);
  CapabilityMask capabilities_enabled() const { return config_.capabilities; }
  CapabilityMask capabilities_present() const { return present_; }
  const Sensed &sensed() const { return sensed_; }
  // Live effects (effect.h, live_state.h): an effect that draws what the display senses, and can save its state.
  // On the device: the values of each step such an effect draws, those of its live capabilities only, go to the
  // recorder (the web channel sends them on); live_snapshot() writes the running one's state after the current step,
  // false if there is none.
  using LiveRecorder = std::function<void(uint32_t step, const Sensed &sensed, CapabilityMask live)>;
  void set_live_recorder(LiveRecorder recorder) { live_recorder_ = std::move(recorder); }
  bool live_snapshot(std::vector<uint8_t> &out) const;
  // Whether live_snapshot() would write one now: a live effect that saves its state is drawn. With effect() and
  // effect_since(), what tells the web channel when to send a new snapshot (the effect restarted, or came back).
  bool live_followable() const;
  // A live effect is drawn (its required capabilities and one of its live ones present): on a mirror too, what the
  // card tells the add-on's relay it shows, to get the live feature's messages.
  bool live_drawn() const { return live_drawn_(); }
  uint32_t effect_since() const { return effect_since_; }
  // On a mirror: a snapshot the device took, loaded when the mirror reaches its step (or at once, going back to it,
  // when the mirror is already past it), if the effect is still the one it was taken from; then the values of each
  // step after it. A mirror that follows a live effect so knows its frames (frame_known()). A step whose values have
  // not come yet holds the mirror (its frame stays) while it is at most kLiveWaitSteps behind; further behind, it stops
  // following, until the next snapshot. live_state() is false if the snapshot is malformed.
  bool live_state(const uint8_t *data, size_t size);
  void live_sensed(uint32_t step, const Sensed &sensed);
  bool live_following() const { return live_following_; }
  static constexpr uint32_t kLiveWaitSteps = 30;  // 1 s
  // OTA: its start, its progress (0 to 1, smoothed by the platform), its end. The OTA screen gets the progress in
  // ScreenContext::progress and its outcome in the status ("" while running, "DONE" or "ERROR").
  void on_ota_start() {
    ota_progress_ = 0;
    ota_status_ = "";
    set_state_(State::OTA);
  }
  void on_ota_progress(float fraction) { ota_progress_ = fraction < 0 ? 0 : fraction > 1 ? 1 : fraction; }
  void on_ota_end(bool success) {
    ota_progress_ = success ? 1 : ota_progress_;
    ota_status_ = success ? "DONE" : "ERROR";
  }
  // After a failed OTA (the device does not reboot): back to the mode shown before.
  void on_ota_resume();
  void on_shutdown() { set_state_(State::SHUTDOWN); }
  void set_state_listener(StateListener listener) { listener_ = std::move(listener); }
  // The core's events (types.h, Event), to as many listeners as want them: none in mirror mode.
  using EventListener = std::function<void(const Event &)>;
  void add_event_listener(EventListener listener) { event_listeners_.push_back(std::move(listener)); }

  // Stream mode: E1.31 (sACN) frames own the display while a source sends. The platform hands over every UDP
  // payload of the E1.31 port (kE131Port); the controller checks it, arbitrates between the sources
  // (e131_arbiter.h) and places it (width x height lights, 170 per universe from config.e131_universe,
  // index = y * width + x).
  // - A stream enters the stream mode by itself, from any mode; when it ends (every source terminated, or silent
  //   for kE131DataLossTimeoutMs), the mode before it comes back.
  // - start_stream holds the stream mode: the waiting screen until a source sends, and it stays after the stream.
  // - stop_stream, or another mode asked during a stream, leaves the stream mode, and the current stream is ignored
  //   until it ends, so that it does not take the display back at once.
  // Packets are timed by the current step. True if the packet changed the stream's pixels.
  bool e131(const uint8_t *packet, size_t length);
  uint16_t e131_first_universe() const { return config_.e131_universe; }
  int e131_universe_count() const { return zilloscope::e131_universe_count(int(config_.width) * config_.height); }
  // Packets shown since the start, and the sequence counters of their sources (missing, late).
  uint32_t e131_packets() const { return e131_packets_; }
  const E131Counts &e131_counts() const { return arbiter_.counts(); }

  // The render times of the running effect, or of the mode shown when it is not the effects mode (its view), for a
  // measurement build (the binding's effect_timing option): the binding gives a microsecond clock (wrapping), and
  // takes the times now and then. Without a clock nothing is timed.
  struct EffectTiming {
    uint32_t renders{0};
    uint64_t total_us{0};
    uint32_t max_us{0};
  };
  void set_timing_clock(uint32_t (*clock_us)()) { timing_clock_ = clock_us; }
  // What is timed: the running effect's name in the effects mode, else "mode:<the mode's name>".
  std::string timed() const;
  // The times since the last call, which starts them again from zero.
  EffectTiming take_effect_timing() {
    const EffectTiming timing = timing_;
    timing_ = EffectTiming();
    return timing;
  }
  // A source sends (whatever the mode), and whether its stream is being ignored after stop_stream.
  bool stream_live() const { return arbiter_.live(now_ms_()); }
  bool stream_muted() const { return stream_muted_; }

  // Runs one of the core's services (CORE_SERVICES of components/zilloscope/__init__.py); false if unknown or invalid
  // (and in mirror mode).
  bool call(const std::string &service, const ServiceArgs &args);
  // Whether call() knows this service.
  static bool handles(const std::string &service);

  // Encoded display state (display_state.h): everything a mirror needs, apart from the notification text. Every
  // change applies from the start of a step: lifecycle changes at the step they are decided in, before drawing;
  // services and settings at the next step. Mode and effect names are valid_item_name(): the state stays under
  // kMaxDisplayState characters.
  std::string display_state() const;
  const std::string &notification_text() const { return current_.text; }
  // Mirror mode: follow a device's display state instead of running the lifecycle. A state is applied when the
  // mirror reaches its step (states received ahead wait in a queue). False if malformed.
  void set_mirror_mode() { mirror_ = true; }
  // Mirror only: at most `steps` steps run by one tick (0: no bound), the rest by the next ticks; step() tells how far
  // it got. A page coming back after a pause catches up over several frames instead of freezing in one: the steps in
  // between are not shown, the one reached is the device's.
  void set_step_budget(uint32_t steps) { step_budget_ = steps; }
  bool mirror(const std::string &display_state, const std::string &notification_text);

  // Mirror only: the device publishes nothing (unavailable in Home Assistant). frame() is then the offline screen,
  // `since` its status line ("SINCE 14:32"); the controller keeps running underneath.
  void set_offline(bool offline, const std::string &since);
  bool offline() const { return offline_; }

  // What the display shows: the controller's canvas, or the offline screen.
  const Canvas &frame() const { return offline_ ? offline_canvas_ : canvas_; }
  const Canvas &canvas() const { return canvas_; }
  // False on a mirror while the device shows a mode that is not mirrored (Mode::mirrored, the paint mode), an effect
  // drawing values of its capabilities (EffectCapabilities::live) that the mirror does not follow (live_state()), or
  // updates (OTA): frame() is not what the device shows, the card and the simulator page show a placeholder instead.
  bool frame_known() const;
  // False while the controller shows a mode that is not mirrored, a live effect or an update: its mirrors cannot know
  // the frame (the simulator then sends its frames to its page, as for the stream mode).
  bool mirrorable() const;
  // The first mode of a type, or nullptr (a feature finds its mode: the paint page its paint mode).
  Mode *find_mode_of_type(const std::string &type) const;
  State state() const { return state_; }
  const std::string &mode() const { return mode_; }
  std::string effect() const;
  // Names of the modes and effects, in configuration order (the card builds its buttons from them).
  std::vector<std::string> modes() const;
  std::vector<std::string> effects() const;
  // The type of a mode ("clock", "weather", "effects", "paint"...), "" if none has this name (the page's icons).
  const char *mode_type(const std::string &name) const;
  // The Home Assistant values set by set_input, by key (the page's mirror gets them from the device).
  const Inputs &input_values() const { return inputs_; }
  // Changes with what the device publishes (display state, notification text) and with its inputs: what a reader
  // of these (the web page's home tab) compares instead of rebuilding them at every step.
  uint32_t revision() const { return revision_; }
  uint8_t brightness() const { return brightness_; }
  float brightness_percent() const { return brightness_percent_; }
  bool display_on() const { return display_on_; }
  uint32_t step() const { return step_; }
  // Estimated power of the last frame, in watts (config.full_white_watts = full white at full brightness). Computed
  // when asked, a pass over the canvas: only the simulator asks, the device pays nothing.
  float estimated_power_w();
  size_t pending_notifications() const { return queue_.size(); }

  // A notification's text, at most: Home Assistant keeps 255 characters of a state, and the text is published as the
  // display_notification sensor that the card's mirror reads. Cut there on the device, so that it draws what the
  // mirror receives.
  static constexpr size_t kMaxNotificationBytes = 255;
  static constexpr uint32_t kMaxCatchUpSteps = 1820;  // ~60 s: what a mirror replays when it joins late
  static constexpr uint32_t kMaxAheadSteps = 300;     // ~10 s: a mirror's state further ahead is applied at once

 private:
  void run_step_(uint32_t step);
  // The icons' reloads (decision 27): a mode entered, a reloading input changed.
  void advance_icons_();
  void advance_lifecycle_();
  void render_state_();
  // Step from which a change made now applies: this one inside a step, else the next one.
  uint32_t change_step_() const { return in_step_ ? step_ : step_ + 1; }
  void changed_() { changed_at_ = change_step_(); }
  void advance_effect_();
  void add_timing_(uint32_t us);  // one render timed (effect_timing)
  // A live effect draws at this step: it has its required capabilities and one of its live ones.
  bool live_drawn_() const;
  // Whether a mirror can know the frame: live_followed, whether it follows the live effect (live_state()).
  bool known_(bool live_followed) const;
  // Mirror, before running step s: loads the snapshot taken at step s - 1 (or earlier: going back there).
  bool apply_live_snapshot_(uint32_t s);
  void advance_capabilities_();
  // Home Assistant's connection, and its values gone "unavailable" after the delay (set_api_connected).
  void advance_ha_();
  void store_input_(const std::string &key, const std::string &value) {
    if (inputs_.text(key) != value) {
      inputs_.set(key, value, change_step_());
      revision_++;
    }
  }
  // What the extensions see of this step (extension.h), with the capabilities present at it.
  StepContext step_context_(CapabilityMask present) const;
  // An extension's settings (ControllerConfig::extension_params), none when the configuration gives none.
  const Params &extension_params_(const std::string &name) const;
  void advance_stream_();
  uint32_t now_ms_() const { return step_ * kStepMs; }  // wraps around: E131Arbiter takes differences
  // Leaves the stream mode for the mode before it.
  void leave_stream_();
  void rewind_(uint32_t step);
  void mirror_tick_(uint32_t step);
  void set_state_(State state);
  void start_screen_();
  void publish_(const char *key, const std::string &value);
  void publish_display_();
  void enter_mode_(const std::string &name);
  std::string start_mode_();
  void advance_(uint32_t step);
  int mode_index_(const std::string &name) const;
  std::string default_mode_() const;
  Mode *current_mode_() const;
  bool effects_mode_() const;
  void render_slot_(Slot slot, Canvas &canvas, uint64_t now_ms, const char *status);
  // Services (call()), one handler each.
  struct ServiceHandler {
    const char *name;
    bool (Controller::*handle)(const ServiceArgs &args);
  };
  static const ServiceHandler kServiceHandlers[];
  bool service_mode_(const ServiceArgs &args);
  bool service_mode_next_(const ServiceArgs &args);
  bool service_mode_prev_(const ServiceArgs &args);
  bool service_start_effect_(const ServiceArgs &args);
  bool service_stop_effect_(const ServiceArgs &args);
  bool service_next_effect_(const ServiceArgs &args);
  bool service_previous_effect_(const ServiceArgs &args);
  bool service_notify_(const ServiceArgs &args);
  bool service_notify_timed_(const ServiceArgs &args);
  bool service_start_stream_(const ServiceArgs &args);
  bool service_stop_stream_(const ServiceArgs &args);
  bool service_item_(const ServiceArgs &args);
  bool service_item_next_(const ServiceArgs &args);
  bool service_item_prev_(const ServiceArgs &args);
  bool service_item_rotation_(const ServiceArgs &args);
  bool step_mode_(int step);
  bool step_item_(int step);
  // The choice of `item` in the current mode from this step (Home Assistant's: decision 5 of the tiles mode).
  void choose_item_(int item, bool rotate, bool entered);
  int shown_item_();  // the item the current mode shows at this step with the choice, -1 for none
  void publish_item_();
  bool step_effect_(int step);
  bool notify_(const ServiceArgs &args, uint32_t timeout_s);

  void start_effect_(int index);
  void start_effect_at_(int index, uint32_t since_step);
  void stop_effect_();
  void push_notification_(int type, const std::string &text, uint32_t timeout_ms);
  void show_next_notification_();
  void render_mode_();
  bool render_notification_();
  void update_brightness_();
  // In 64 bits: 32 would wrap after 49.7 days (a jump in every animation); the step itself wraps after 4.5 years.
  uint64_t elapsed_ms_(uint32_t since) const { return uint64_t(step_ - since) * kStepMs; }
  uint64_t step_ms_() const { return uint64_t(step_) * kStepMs; }  // the step's time, for modes and screens
  Rng scene_rng_(const char *scene, uint32_t since) const;

  struct Configured {
    std::string name, type;
    Params params;
  };

  ControllerConfig config_;
  Registry &registry_;
  RemoteIcons remote_icons_{registry_.icons()};
  std::vector<IconRequest> icon_requests_;  // asked, not taken yet (icon_requests)
  std::vector<IconRequest> waiting_icons_;  // relative to Home Assistant, its address unknown (network_icon_requests)
  std::vector<PictureWant> picture_wants_;  // the mode shown's, at each step (advance_icons_)
  bool icons_started_{false};
  std::string icons_mode_;
  std::vector<std::pair<std::string, std::string>> icon_reload_keys_;  // input key, mode
  std::map<std::string, uint32_t> icon_reload_seen_;  // input key: the step of its last change acted on
  std::vector<std::unique_ptr<Extension>> extensions_;  // the capabilities' by name, then those added
  Extension::Publisher extension_publisher_;
  struct DeclaredSetting {
    std::string extension, key, value;
    uint32_t version;
  };
  std::vector<DeclaredSetting> settings_;
  SettingsStore *settings_store_{nullptr};
  DeclaredSetting *find_setting_(const std::string &extension, const std::string &key);
  // The setup assistants (setup_session.h; a mirror follows its session from the display state)
  SetupSession setup_{[this](const std::string &name) { return setup_procedure_(name); }, [this] { changed_(); }};
  SetupProcedure *setup_procedure_(const std::string &extension) const;
  // Screens by slot. Splash and waiting are created again at each start (stateful), from their type and options.
  Configured screen_types_[size_t(Slot::COUNT)];
  std::unique_ptr<Screen> screens_[size_t(Slot::COUNT)];
  std::unique_ptr<NotificationScreen> notification_screen_;
  std::vector<std::unique_ptr<Mode>> modes_;  // each named (Mode::name())
  std::vector<Configured> effects_;
  Canvas canvas_;
  // The effect draws in its own canvas: its state depends on nothing but (seed, effect, start step), whatever
  // was shown before or over it (notifications), so that a mirror joining late can replay it.
  Canvas effect_canvas_;
  Inputs inputs_;
  // The keys whose last value came from Home Assistant, and its connection (set_api_connected): as the platform last
  // said, as the current step has it, the step it was last seen gone at (ha_lost_set_: since then), and whether its
  // values went "unavailable".
  std::set<std::string> ha_keys_;
  bool api_connected_next_{false}, api_connected_{false};
  bool ha_lost_set_{false}, ha_expired_{false};
  uint32_t ha_lost_step_{0};
  WallClock clock_;
  StateListener listener_;
  std::vector<EventListener> event_listeners_;
  void emit_(EventKind kind, const std::string &name, int value = 0);
  bool mirror_{false};
  uint32_t step_budget_{0};  // mirror: steps run by one tick at most (0: no bound)
  bool started_{false};
  uint32_t step_{0};
  bool in_step_{false};
  uint32_t changed_at_{0};
  // The steps skipped by the time jumps so far (advance_). A jump moves the start steps of the running scenes, so
  // that they go on where they were: their generators are seeded from (start step - seed_shift_), which a jump leaves
  // unchanged, and the mirrors, which restart and replay a scene whose start step moved, seed it the same way.
  uint32_t seed_shift_{0};
  bool notification_done_{false};  // the shown notification ended at the last step

  State state_{State::SPLASH};
  uint32_t state_since_{0};
  uint8_t brightness_{255};
  float brightness_percent_{100};
  bool display_on_{true};
  // What the extensions' rules ask of the step (extension.h, StepRequests): a limit of the brightness, the darkness.
  float rule_limit_{100};
  bool rule_off_{false};
  // estimated_power_w's light per channel value after the driver's gamma (0..65535), built for power_table_gamma_.
  uint16_t power_table_[256]{};
  float power_table_gamma_{0};

  std::string mode_;
  float ota_progress_{0};
  const char *ota_status_{""};
  std::string pending_mode_;  // asked during the splash or the wait, entered when they end
  int effect_index_{-1};
  int last_effect_index_{0};
  uint32_t effect_since_{0};
  ItemChoice item_choice_;    // in the current mode, published in the display state (a mirror takes the device's)
  bool item_rotation_{true};  // the Item Rotation switch's, for the modes entered next
  std::string published_item_{"\x01"};  // the item sensor's last value (none yet)
  int published_rotation_{-1};
  std::unique_ptr<Effect> effect_;
  EffectCapabilities effect_capabilities_;  // the running effect's
  Rng effect_rng_;
  uint32_t (*timing_clock_)(){nullptr};
  EffectTiming timing_;
  // Splash and waiting: the running screen and its generator, alive only in their state.
  std::unique_ptr<Screen> stateful_screen_;
  Rng screen_rng_;
  bool offline_{false};
  std::string offline_since_;
  Canvas offline_canvas_;

  E131Arbiter arbiter_;
  std::vector<uint8_t> stream_rgb_;  // width x height RGB, from the E1.31 packets
  uint32_t e131_packets_{0};
  bool stream_held_{false};   // start_stream: the stream mode stays without a source
  bool stream_muted_{false};  // stop_stream or another mode: the current stream is ignored until it ends
  // Stream mode: frames are coming (else the waiting screen). Decided by the device at a step, published to the
  // mirrors; stream_live() is the arbiter's view right now.
  bool published_live_{false};
  // Whether the device has the time (published: the waiting screen shows it, a mirror's own clock is always set).
  bool clock_published_{false};
  int16_t utc_offset_published_{0};
  std::string mode_before_stream_;
  // Capabilities: as the platform last said (present_next_, sensed_next_), and as the current step has them.
  CapabilityMask present_next_{0}, present_{0};
  Sensed sensed_next_, sensed_;
  Sensed sensed_raw_next_, sensed_raw_;  // before the extensions' corrections
  std::map<std::string, float> peaks_next_, peaks_;

  // Live effects: the device's recorder; a mirror's snapshots and values waiting for their step, and whether it
  // follows the running effect (from a snapshot, with the values of every step since).
  LiveRecorder live_recorder_;
  struct LiveSnapshot {
    uint32_t step{0}, effect_since{0}, rng{0};
    std::string effect;
    std::vector<uint8_t> state;
  };
  std::deque<LiveSnapshot> live_snapshots_;
  std::deque<std::pair<uint32_t, Sensed>> live_values_;
  bool live_following_{false};

  std::deque<Notification> queue_;
  Notification current_;
  std::string published_display_, published_text_;
  uint32_t revision_{0};
  // Mirror: what the last display state restarted, replayed on the next tick.
  bool replay_screen_{false}, replay_effect_{false};
  // Display states received ahead of their step (the mirror shows the past), applied when it is reached.
  struct PendingState {
    DisplayState state;
    std::string text;
  };
  std::deque<PendingState> pending_;
  void apply_mirror_(const PendingState &state);
};

}  // namespace zilloscope
