#include "tiles_mode.h"

#include <cmath>
#include <cstdlib>

namespace zilloscope {

namespace {

// "#rrggbb" (tiles_config.color).
Rgb color_of(const std::string &text) {
  return Rgb::hex(uint32_t(std::strtoul(text.c_str() + (text.empty() || text[0] != '#' ? 0 : 1), nullptr, 16)));
}

float float_of(const std::string &text) { return std::strtof(text.c_str(), nullptr); }

// The lines of a text, each split once at its tab: "state\ttext\n...".
std::vector<std::pair<std::string, std::string>> pairs_of(const std::string &text) {
  std::vector<std::pair<std::string, std::string>> out;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    const std::string line = text.substr(start, end - start);
    const size_t tab = line.find('\t');
    out.emplace_back(line.substr(0, tab), tab == std::string::npos ? std::string() : line.substr(tab + 1));
    start = end + 1;
  }
  return out;
}

ValueFormat format_of(const Params &params, const std::string &prefix) {
  ValueFormat format;
  auto text = [&](const char *key) { return param_text(params, (prefix + "format." + key).c_str()); };
  auto flag = [&](const char *key) { return param_bool(params, (prefix + "format." + key).c_str(), false); };
  format.locale = text("locale") == "fr" ? Locale::FR : Locale::EN;
  const std::string decimals = text("decimals");
  if (!decimals.empty())
    format.decimals = std::atoi(decimals.c_str());
  const std::string scale = text("scale");
  if (!scale.empty() && !parse_decimal(scale, format.scale))
    format.scale = Decimal{1, 0};
  format.compact = flag("compact");
  format.thousands = flag("thousands");
  const std::string duration = text("duration");
  format.duration = duration == "units" ? DurationStyle::UNITS : duration == "clock" ? DurationStyle::CLOCK
                                                                                      : DurationStyle::NONE;
  format.countdown = flag("countdown");
  format.prefix = text("prefix");
  format.suffix = text("suffix");
  for (const auto &state : pairs_of(param_text(params, (prefix + "states").c_str())))
    format.states.push_back({state.first, state.second});
  return format;
}

// A decimal's text: "-12.05" (mantissa -1205, exponent -2), "1200" (12, 2).
std::string decimal_string(int64_t mantissa, int exponent) {
  const bool negative = mantissa < 0;
  std::string digits = std::to_string(negative ? -mantissa : mantissa);
  if (exponent >= 0) {
    if (mantissa != 0)
      digits.append(size_t(exponent), '0');
  } else {
    const size_t decimals = size_t(-exponent);
    if (digits.size() <= decimals)
      digits.insert(0, decimals + 1 - digits.size(), '0');
    digits.insert(digits.size() - decimals, ".");
  }
  return negative && mantissa != 0 ? "-" + digits : digits;
}

}  // namespace

std::string count_between(const std::string &before, const std::string &after, uint32_t age_ms, uint32_t duration_ms) {
  Decimal from, to;
  if (!parse_decimal(before, from) || !parse_decimal(after, to))
    return std::string();
  if (age_ms >= duration_ms)
    return after;
  // On the smaller exponent, both mantissas within 10^15: their difference times 1000 stays in 64 bits.
  constexpr int64_t kLimit = 1000000000000000LL;
  const int exponent = from.exponent < to.exponent ? from.exponent : to.exponent;
  auto align = [&](Decimal &d) {
    for (int e = d.exponent; e > exponent; e--) {
      if (d.mantissa > kLimit || d.mantissa < -kLimit)
        return false;
      d.mantissa *= 10;
    }
    d.exponent = exponent;
    return d.mantissa <= kLimit && d.mantissa >= -kLimit;
  };
  if (!align(from) || !align(to))
    return std::string();
  const int64_t left = int64_t(duration_ms - age_ms), whole = int64_t(duration_ms);
  // 1 - (1 - p)^2 in thousandths, p = age / duration.
  const int64_t eased = 1000 - (1000 * left * left + whole * whole / 2) / (whole * whole);
  return decimal_string(from.mantissa + (to.mantissa - from.mantissa) * eased / 1000, exponent);
}

TilesMode::TilesMode(std::unique_ptr<TilesView> view, const Params &params, const IconTable &icons)
    : view_(std::move(view)),
      transition_ms_(uint32_t(param_int(params, "transition_ms", 400))),
      change_ms_(uint32_t(param_int(params, "change_ms", 0))),
      show_on_change_(param_bool(params, "show_on_change", false)),
      reload_entity_(param_text(params, "reload.entity")) {
  const uint32_t dwell_ms = uint32_t(param_int(params, "dwell_ms", 8000));
  Transition transition = Transition::SLIDE_LEFT;
  transition_from_name(param_text(params, "transition", "slide_left"), transition);
  const long count = param_int(params, "items", 0);
  for (long i = 0; i < count; i++) {
    const std::string at = "i" + std::to_string(i) + ".";
    auto text = [&](const std::string &key) { return param_text(params, (at + key).c_str()); };
    Item item;
    item.label = text("label");
    item.name = text("name");
    if (item.name.empty())
      item.name = item.label.empty() ? "item " + std::to_string(i + 1) : item.label;
    if (!text("icon").empty())
      item.icon = icons.find(text("icon"));
    item.dwell_ms = uint32_t(param_int(params, (at + "dwell_ms").c_str(), dwell_ms));
    if (item.dwell_ms == 0)
      item.dwell_ms = 1;
    item.transition = transition;
    if (!text("transition").empty())
      transition_from_name(text("transition"), item.transition);
    item.if_entity = text("if.entity");
    item.has_condition = !item.if_entity.empty();
    item.if_attribute = text("if.attribute");
    for (const auto &state : pairs_of(text("if.states")))
      item.if_states.push_back(state.first);
    item.has_above = !text("if.above").empty();
    item.has_below = !text("if.below").empty();
    item.above = float_of(text("if.above"));
    item.below = float_of(text("if.below"));
    const long rows = param_int(params, (at + "rows").c_str(), 0);
    for (long j = 0; j < rows; j++) {
      const std::string prefix = at + "r" + std::to_string(j) + ".";
      auto row_text = [&](const char *key) { return param_text(params, (prefix + key).c_str()); };
      Row row;
      row.label = row_text("label");
      row.value.entity = row_text("entity");
      row.value.attribute = row_text("attribute");
      row.value.format = format_of(params, prefix);
      row.unit = row_text("unit");
      row.unit_auto = row.unit == "auto";
      row.has_color = !row_text("color").empty();
      row.color = color_of(row_text("color"));
      for (const auto &threshold : pairs_of(row_text("thresholds")))
        row.thresholds.emplace_back(float_of(threshold.first), color_of(threshold.second));
      row.style = row_text("style");
      if (row.style.empty())
        row.style = "value";
      row.on_change = row_text("on_change");
      if (row.on_change.empty())
        row.on_change = "none";
      row.min = float_of(row_text("min"));
      row.max = float_of(row_text("max"));
      row.milestone = float_of(row_text("milestone"));
      row.detail.entity = row_text("detail.entity");
      row.has_detail = !row.detail.entity.empty();
      row.detail.attribute = row_text("detail.attribute");
      row.detail.format = format_of(params, prefix + "detail.");
      item.rows.push_back(std::move(row));
    }
    items_.push_back(std::move(item));
  }
}

void TilesMode::build_keys_() const {
  if (keys_name_ == name())
    return;
  keys_name_ = name();
  for (size_t i = 0; i < items_.size(); i++) {
    const Item &item = items_[i];
    const std::string at = name() + ".i" + std::to_string(i);
    item.if_key = at + ".if";
    for (size_t j = 0; j < item.rows.size(); j++) {
      const Row &row = item.rows[j];
      row.value.key = at + ".r" + std::to_string(j);
      row.unit_key = row.value.key + ".unit";
      row.detail.key = row.value.key + ".detail";
    }
  }
}

bool TilesMode::condition_(const Item &item, const Inputs &inputs) const {
  if (!item.has_condition)
    return true;
  const std::string *value = inputs.usable(item.if_key);
  if (value == nullptr)
    return false;
  if (!item.if_states.empty()) {
    for (const std::string &state : item.if_states)
      if (*value == state)
        return true;
    return false;
  }
  const float number = inputs.number(item.if_key);
  if (std::isnan(number))
    return false;
  return (!item.has_above || number > item.above) && (!item.has_below || number < item.below);
}

bool TilesMode::showable_(const Item &item, const Inputs &inputs) const {
  if (!condition_(item, inputs))
    return false;
  for (const Row &row : item.rows)
    if (inputs.has(row.value.key))
      return true;
  return false;
}

void TilesMode::showable_list_(const Inputs &inputs) {
  build_keys_();
  // The items that can be shown; none: those whose condition holds, their values unavailable.
  showable_items_.clear();
  for (size_t i = 0; i < items_.size(); i++)
    if (showable_(items_[i], inputs))
      showable_items_.push_back(int(i));
  if (showable_items_.empty())
    for (size_t i = 0; i < items_.size(); i++)
      if (condition_(items_[i], inputs))
        showable_items_.push_back(int(i));
}

TilesMode::Shown TilesMode::shown(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) {
  showable_list_(inputs);
  Shown shown;
  // Home Assistant's choice: the item from its step (the transition from the one shown then), for its dwell, or for
  // as long as the rotation is off.
  const bool chosen = choice.item >= 0 && size_t(choice.item) < items_.size() &&
                      now_ms >= uint64_t(choice.since_step) * kStepMs;
  const uint64_t chosen_ms = uint64_t(choice.since_step) * kStepMs;
  if (chosen && (!choice.rotate || now_ms - chosen_ms < items_[size_t(choice.item)].dwell_ms)) {
    const Item &item = items_[size_t(choice.item)];
    shown.item = choice.item;
    shown.since_ms = chosen_ms;
    const uint64_t elapsed = now_ms - chosen_ms;
    if (choice.from >= 0 && size_t(choice.from) < items_.size() && choice.from != choice.item &&
        item.transition != Transition::CUT && elapsed < transition_ms_) {
      shown.previous = choice.from;
      shown.elapsed_ms = uint32_t(elapsed);
      shown.transition = item.transition;
    }
    return shown;
  }
  if (showable_items_.empty())
    return shown;
  // A value that just changed brings its item on screen while its change animates (the latest change wins).
  if (show_on_change_ && change_ms_ > 0) {
    uint64_t latest = 0;
    for (int index : showable_items_)
      for (const Row &row : items_[size_t(index)].rows) {
        uint64_t changed = 0;
        if (inputs.previous(row.value.key) != nullptr && inputs.changed_ms(row.value.key, changed) &&
            changed <= now_ms && now_ms - changed < change_ms_ && (shown.item < 0 || changed > latest)) {
          shown.item = index;
          latest = changed;
        }
      }
    if (shown.item >= 0) {
      shown.since_ms = latest;
      return shown;
    }
  }
  // In turn, each for its dwell: from the epoch; after a chosen item, from the end of its dwell and from the item
  // after it in the list.
  const size_t count = showable_items_.size();
  size_t first = 0;
  uint64_t origin = 0;
  if (chosen) {
    origin = chosen_ms + items_[size_t(choice.item)].dwell_ms;
    while (first < count && showable_items_[first] <= choice.item)
      first++;
    first %= count;
  }
  auto ordered = [&](size_t k) { return showable_items_[(first + k) % count]; };
  uint64_t cycle = 0;
  for (int index : showable_items_)
    cycle += items_[size_t(index)].dwell_ms;
  const uint64_t since_origin = now_ms - origin;
  uint64_t at = since_origin % cycle, start = 0;
  size_t position = 0;
  while (at >= start + items_[size_t(ordered(position))].dwell_ms) {
    start += items_[size_t(ordered(position))].dwell_ms;
    position++;
  }
  const Item &item = items_[size_t(ordered(position))];
  shown.item = ordered(position);
  shown.since_ms = now_ms - (at - start);
  const uint64_t elapsed = now_ms - shown.since_ms;
  // Before the first of the first turn after a choice: the chosen item; otherwise the one before in the turn.
  const int previous = chosen && position == 0 && since_origin < cycle ? choice.item
                                                                        : ordered((position + count - 1) % count);
  if (previous != shown.item && item.transition != Transition::CUT && elapsed < transition_ms_) {
    shown.previous = previous;
    shown.elapsed_ms = uint32_t(elapsed);
    shown.transition = item.transition;
  }
  return shown;
}

std::vector<std::string> TilesMode::item_names() const {
  std::vector<std::string> names;
  for (const Item &item : items_)
    names.push_back(item.name);
  return names;
}

int TilesMode::shown_item(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) {
  return shown(now_ms, inputs, choice).item;
}

int TilesMode::step_item(int from, int step, const Inputs &inputs) {
  showable_list_(inputs);
  std::vector<int> order = showable_items_;
  if (order.empty())
    for (size_t i = 0; i < items_.size(); i++)
      order.push_back(int(i));
  if (order.empty())
    return -1;
  const int count = int(order.size());
  for (int k = 0; k < count; k++)
    if (order[size_t(k)] == from)
      return order[size_t(((k + step) % count + count) % count)];
  // From an item it would not show (or none): the next one after it in the list, or the one before it
  if (step >= 0) {
    for (int index : order)
      if (index > from)
        return index;
    return order.front();
  }
  for (int k = count - 1; k >= 0; k--)
    if (order[size_t(k)] < from)
      return order[size_t(k)];
  return order.back();
}

void TilesMode::fill_(TileItem &out, int index, uint64_t shown_ms, uint8_t position, uint8_t count, uint64_t now_ms,
                      const WallClock &clock, const Inputs &inputs) const {
  // A countdown counts on the wall clock (the step's, the same everywhere), not on the steps' time; none without it.
  const uint64_t wall_ms =
      clock.valid ? uint64_t(epoch_seconds(clock.year, clock.month, clock.day, clock.hour, clock.minute, clock.second,
                                           clock.utc_offset_min)) * 1000
                  : 0;
  auto text_of = [&](const std::string *value, const ValueFormat &format) {
    if (value == nullptr || (format.countdown && !clock.valid))
      return std::string();
    return format_value(*value, format, wall_ms);
  };
  const Item &item = items_[size_t(index)];
  out.label = item.label;
  out.icon = item.icon;
  out.shown_ms = shown_ms;
  out.index = position;
  out.count = count;
  out.rows.resize(item.rows.size());
  for (size_t j = 0; j < item.rows.size(); j++) {
    const Row &row = item.rows[j];
    TileRow &tile = out.rows[j];
    tile.label = row.label;
    tile.style = row.style;
    tile.on_change = row.on_change;
    const std::string *value = inputs.usable(row.value.key);
    tile.available = value != nullptr && (!row.value.format.countdown || clock.valid);
    tile.text = text_of(value, row.value.format);
    const std::string *previous = inputs.previous(row.value.key);
    tile.previous_text = text_of(previous, row.value.format);
    uint64_t changed = 0;
    tile.change_age_ms = TileRow::kNoChange;
    if (previous != nullptr && inputs.changed_ms(row.value.key, changed))
      tile.change_age_ms = now_ms >= changed ? now_ms - changed : 0;
    float number = inputs.number(row.value.key);
    if (row.on_change == "count" && value != nullptr && previous != nullptr && !row.value.format.countdown &&
        tile.change_age_ms < change_ms_) {
      // The gauge and the thresholds' colour follow the value counted.
      const std::string counted = count_between(*previous, *value, uint32_t(tile.change_age_ms), change_ms_);
      if (!counted.empty()) {
        tile.text = format_value(counted, row.value.format, wall_ms);
        number = float_of(counted);
      }
    }
    if (row.unit_auto) {
      const std::string *unit = inputs.usable(row.unit_key);
      tile.unit = unit != nullptr ? *unit : std::string();
    } else {
      tile.unit = row.unit;
    }
    tile.fraction_permille = -1;
    if ((row.style == "gauge" || row.style == "bar") && !std::isnan(number) && row.max > row.min) {
      const float share = (number - row.min) * 1000.0f / (row.max - row.min);
      tile.fraction_permille = share <= 0.0f ? 0 : share >= 1000.0f ? 1000 : int(std::floor(share + 0.5f));
    }
    tile.has_color = row.has_color;
    tile.color = row.color;
    if (!std::isnan(number))
      for (const auto &threshold : row.thresholds)
        if (number > threshold.first) {
          tile.has_color = true;
          tile.color = threshold.second;
        }
    tile.milestone_crossed = false;
    if (row.milestone > 0.0f && previous != nullptr) {
      const float before = inputs.previous_number(row.value.key);
      tile.milestone_crossed = !std::isnan(number) && !std::isnan(before) &&
                               std::floor(number / row.milestone) > std::floor(before / row.milestone);
    }
    const std::string *detail = row.has_detail ? inputs.usable(row.detail.key) : nullptr;
    tile.detail = text_of(detail, row.detail.format);
  }
}

void TilesMode::draw_(Canvas &canvas, int index, uint64_t since_ms, uint8_t position, uint8_t count,
                      const ModeContext &ctx) {
  fill_(tile_, index, ctx.now_ms - since_ms, position, count, ctx.now_ms, ctx.clock, ctx.inputs);
  view_->render(canvas, tile_, ViewContext{ctx.now_ms, ctx.dt_ms});
}

void TilesMode::render(Canvas &canvas, const ModeContext &ctx) {
  const Shown shown = this->shown(ctx.now_ms, ctx.inputs, ctx.choice != nullptr ? *ctx.choice : ItemChoice());
  if (shown.item < 0)
    return;
  const uint8_t count = uint8_t(showable_items_.size());
  auto position_of = [&](int index) {
    for (size_t k = 0; k < showable_items_.size(); k++)
      if (showable_items_[k] == index)
        return uint8_t(k);
    return uint8_t(0);
  };
  if (shown.previous < 0) {
    draw_(canvas, shown.item, shown.since_ms, position_of(shown.item), count, ctx);
    return;
  }
  if (!from_ || from_->width() != canvas.width() || from_->height() != canvas.height()) {
    from_.reset(new Canvas(canvas.width(), canvas.height()));
    to_.reset(new Canvas(canvas.width(), canvas.height()));
  }
  const uint64_t previous_since = shown.since_ms - items_[size_t(shown.previous)].dwell_ms;
  from_->clear();
  draw_(*from_, shown.previous, previous_since, position_of(shown.previous), count, ctx);
  to_->clear();
  draw_(*to_, shown.item, shown.since_ms, position_of(shown.item), count, ctx);
  // The dissolve's order: drawn from the time the item came on screen, the same everywhere.
  const uint32_t seed = transition_hash(uint32_t(shown.since_ms) ^ transition_hash(uint32_t(shown.since_ms >> 32)));
  compose_transition(canvas, *from_, *to_, shown.transition, shown.elapsed_ms, transition_ms_, seed);
}

std::vector<InputSpec> TilesMode::inputs() const {
  build_keys_();
  std::vector<InputSpec> specs;
  if (!reload_entity_.empty())
    specs.push_back({name() + ".reload", reload_entity_, ""});
  for (const Item &item : items_) {
    if (item.has_condition)
      specs.push_back({item.if_key, item.if_entity, item.if_attribute});
    for (const Row &row : item.rows) {
      specs.push_back({row.value.key, row.value.entity, row.value.attribute});
      if (row.unit_auto)
        specs.push_back({row.unit_key, row.value.entity, "unit_of_measurement"});
      if (row.has_detail)
        specs.push_back({row.detail.key, row.detail.entity, row.detail.attribute});
    }
  }
  return specs;
}

void zilloscope_mode_tiles_register(Registry &registry) {
  registry.modes().add("tiles", [](const Params &params, Registry &registry) -> std::unique_ptr<Mode> {
    std::unique_ptr<TilesView> view = registry.views<TilesView>().make(param_text(params, "view"), params, registry);
    if (!view)
      return nullptr;
    return std::unique_ptr<Mode>(new TilesMode(std::move(view), params, registry.icons()));
  });
}

}  // namespace zilloscope
