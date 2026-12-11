#include "media_mode.h"

#include "../zilloscope/value_format.h"

namespace zilloscope {

namespace {

// volume_level ("0.55") in thousandths, rounded; -1 when it is not a number.
int permille_of(const std::string *text) {
  Decimal value;
  if (text == nullptr || !parse_decimal(*text, value))
    return -1;
  // In ten-thousandths first, then rounded to the thousandth.
  int64_t units = value.mantissa;
  int exponent = value.exponent + 4;
  for (; exponent > 0; exponent--) {
    if (units > 100000 || units < -100000)
      return units < 0 ? 0 : 1000;
    units *= 10;
  }
  for (; exponent < 0 && units != 0; exponent++)
    units /= 10;
  const int64_t permille = (units + 5) / 10;
  return permille < 0 ? 0 : permille > 1000 ? 1000 : int(permille);
}

// is_volume_muted as the API gives it ("on", "True"...).
bool true_of(const std::string *text) {
  return text != nullptr && (*text == "on" || *text == "true" || *text == "True" || *text == "1");
}

const char *const kFieldNames[] = {"state",       "title",  "artist", "album",         "duration", "position",
                                   "position_at", "volume", "muted",  "friendly_name", "picture",  "picture_local"};
const char *const kAttributes[] = {"",
                                   "media_title",
                                   "media_artist",
                                   "media_album_name",
                                   "media_duration",
                                   "media_position",
                                   "media_position_updated_at",
                                   "volume_level",
                                   "is_volume_muted",
                                   "friendly_name",
                                   "entity_picture",
                                   "entity_picture_local"};

}  // namespace

MediaState media_state_from_name(const std::string &state) {
  if (state == "playing")
    return MediaState::PLAYING;
  if (state == "paused")
    return MediaState::PAUSED;
  if (state == "buffering")
    return MediaState::BUFFERING;
  return MediaState::IDLE;
}

std::vector<std::string> MediaMode::default_names_(const Params &params) {
  std::vector<std::string> names;
  const long count = param_int(params, "players", 0);
  for (long i = 0; i < count; i++)
    names.push_back(param_text(params, ("i" + std::to_string(i) + ".entity").c_str()));
  return names;
}

MediaMode::MediaMode(std::unique_ptr<MediaView> view, const Params &params)
    : view_(std::move(view)),
      rotation_(params, default_names_(params)),
      show_volume_(param_bool(params, "show_volume", true)),
      cover_(param_bool(params, "cover", false)) {
  for (size_t i = 0; i < rotation_.size(); i++) {
    const std::string at = "i" + std::to_string(i) + ".";
    Player player;
    player.entity = param_text(params, (at + "entity").c_str());
    player.label = param_text(params, (at + "label").c_str());
    players_.push_back(std::move(player));
  }
}

void MediaMode::build_keys_() const {
  if (keys_name_ == name())
    return;
  keys_name_ = name();
  for (size_t i = 0; i < players_.size(); i++)
    for (int field = 0; field < FIELDS; field++)
      players_[i].keys[field] = name() + ".i" + std::to_string(i) + "." + kFieldNames[field];
}

std::vector<InputSpec> MediaMode::inputs() const {
  build_keys_();
  std::vector<InputSpec> specs;
  for (const Player &player : players_)
    for (int field = 0; field < FIELDS; field++)
      if ((field != FRIENDLY_NAME || player.label.empty()) &&
          ((field != PICTURE && field != PICTURE_LOCAL) || covers_()))
        specs.push_back({player.keys[field], player.entity, kAttributes[field]});
  return specs;
}

std::string MediaMode::cover_name(int index) const { return name() + ".cover" + std::to_string(index); }

void MediaMode::pictures(const Inputs &inputs, std::vector<PictureWant> &out) const {
  if (!covers_())
    return;
  build_keys_();
  const uint16_t size = view_->cover_size();
  for (size_t i = 0; i < players_.size(); i++) {
    const std::string *url = inputs.usable(players_[i].keys[PICTURE]);
    const std::string *local = inputs.usable(players_[i].keys[PICTURE_LOCAL]);
    out.push_back({cover_name(int(i)), size, url != nullptr ? *url : std::string(),
                   local != nullptr ? *local : std::string()});
  }
}

const std::vector<int> &MediaMode::showable(const Inputs &inputs) {
  build_keys_();
  showable_.clear();
  // The players that play or buffer; none: those paused.
  for (const MediaState wanted : {MediaState::PLAYING, MediaState::PAUSED}) {
    for (size_t i = 0; i < players_.size(); i++) {
      const MediaState state = media_state_from_name(inputs.text(players_[i].keys[STATE]));
      if (state == wanted || (wanted == MediaState::PLAYING && state == MediaState::BUFFERING))
        showable_.push_back(int(i));
    }
    if (!showable_.empty())
      break;
  }
  return showable_;
}

RotationShown MediaMode::shown(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) {
  return rotation_.shown(now_ms, showable(inputs), choice);
}

int MediaMode::shown_item(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) {
  return shown(now_ms, inputs, choice).item;
}

int MediaMode::step_item(int from, int step, const Inputs &inputs) {
  return rotation_.step(from, step, showable(inputs));
}

MediaItem MediaMode::item(int index, uint64_t since_ms, uint64_t now_ms, const WallClock &clock,
                          const Inputs &inputs, const RemoteIcons *images) {
  showable(inputs);
  MediaItem out;
  fill_(out, index, since_ms, ItemRotation::position(index, showable_), uint8_t(showable_.size()), now_ms,
        step_epoch_ms(now_ms, clock), inputs, images);
  return out;
}

void MediaMode::fill_(MediaItem &out, int index, uint64_t since_ms, uint8_t position, uint8_t count, uint64_t now_ms,
                      int64_t epoch_ms, const Inputs &inputs, const RemoteIcons *images) const {
  const Player &player = players_[size_t(index)];
  auto value = [&](Field field) { return inputs.usable(player.keys[field]); };
  auto text = [&](Field field) {
    const std::string *found = value(field);
    return found != nullptr ? *found : std::string();
  };
  out.name = player.label;
  if (out.name.empty())
    out.name = text(FRIENDLY_NAME);
  if (out.name.empty())
    out.name = player.entity;
  const std::string state = text(STATE);
  out.state = media_state_from_name(state);
  out.title = text(TITLE);
  out.artist = text(ARTIST);
  out.album = text(ALBUM);
  out.duration_ms = seconds_to_ms(value(DURATION));
  if (out.duration_ms == 0)
    out.duration_ms = -1;
  out.position_ms = media_position_ms(state, value(POSITION), value(POSITION_AT), value(DURATION), epoch_ms);
  out.volume_permille = permille_of(value(VOLUME));
  out.muted = true_of(value(MUTED));
  // The volume's gauge: from the later change of the volume or the mute, not the first values received.
  out.volume_age_ms = MediaItem::kNoChange;
  if (show_volume_)
    for (const Field field : {VOLUME, MUTED}) {
      uint64_t changed = 0;
      if (inputs.previous(player.keys[field]) != nullptr && inputs.changed_ms(player.keys[field], changed)) {
        const uint64_t age = now_ms >= changed ? now_ms - changed : 0;
        if (out.volume_age_ms == MediaItem::kNoChange || age < out.volume_age_ms)
          out.volume_age_ms = age;
      }
    }
  out.shown_ms = now_ms >= since_ms ? now_ms - since_ms : 0;
  out.text_ms = out.shown_ms;
  uint64_t title_changed = 0;
  if (inputs.changed_ms(player.keys[TITLE], title_changed) && title_changed > since_ms)
    out.text_ms = now_ms >= title_changed ? now_ms - title_changed : 0;
  out.index = position;
  out.count = count;
  out.cover = covers_() && images != nullptr ? images->picture(cover_name(index)) : nullptr;
}

void MediaMode::render(Canvas &canvas, const ModeContext &ctx) {
  const RotationShown shown = this->shown(ctx.now_ms, ctx.inputs, ctx.choice != nullptr ? *ctx.choice : ItemChoice());
  const ViewContext view_ctx{ctx.now_ms, ctx.dt_ms};
  if (shown.item < 0) {
    view_->render_idle(canvas, MediaIdle{ctx.clock}, view_ctx);
    return;
  }
  const int64_t epoch_ms = step_epoch_ms(ctx.now_ms, ctx.clock);
  const uint8_t count = uint8_t(showable_.size());
  rotation_.render(canvas, shown, [&](Canvas &target, int index, uint64_t since_ms) {
    fill_(item_, index, since_ms, ItemRotation::position(index, showable_), count, ctx.now_ms, epoch_ms, ctx.inputs,
          ctx.images);
    // A player chosen from Home Assistant that plays nothing: the "nothing playing" screen.
    if (item_.state == MediaState::IDLE)
      view_->render_idle(target, MediaIdle{ctx.clock}, view_ctx);
    else
      view_->render(target, item_, view_ctx);
  });
}

void zilloscope_mode_media_register(Registry &registry) {
  registry.modes().add("media", [](const Params &params, Registry &registry) -> std::unique_ptr<Mode> {
    std::unique_ptr<MediaView> view = registry.views<MediaView>().make(param_text(params, "view"), params, registry);
    if (!view)
      return nullptr;
    return std::unique_ptr<Mode>(new MediaMode(std::move(view), params));
  });
}

}  // namespace zilloscope
