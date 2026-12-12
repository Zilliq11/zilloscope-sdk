#include "setup_session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "params.h"
#include "setup_screen.h"
#include "value_format.h"

namespace zilloscope {

namespace {
// A setup result's key in the settings store, beside the declared settings; and the day it was applied
std::string setup_key(const std::string &key) { return "setup." + key; }
const char kSetupDay[] = "setup.@day";
}  // namespace

void SetupSession::add_default(const std::string &name, const std::string &key, const std::string &value) {
  defaults_[name][key] = value;
  cache_.erase(name);
}

SetupValues SetupSession::values(const std::string &name) const {
  Cache &cache = cache_[name];
  if (cache.values_known)
    return cache.values;
  SetupProcedure *procedure = find_(name);
  SetupValues values;
  if (procedure == nullptr || !load_(name, procedure->info(), values)) {
    const auto found = defaults_.find(name);
    values = found != defaults_.end() ? found->second : SetupValues();
  }
  cache.values = values;
  cache.values_known = true;
  return values;
}

bool SetupSession::load_(const std::string &name, const SetupInfo &info, SetupValues &kept) const {
  kept.clear();
  if (store_ == nullptr || info.results.empty())
    return false;
  for (const std::string &key : info.results) {
    std::string value;
    if (!store_->load(name, setup_key(key), info.version, value)) {
      kept.clear();
      return false;
    }
    kept[key] = value;
  }
  return true;
}

std::string SetupSession::state(const std::string &name) const {
  Cache &cache = cache_[name];
  if (!cache.state_known) {
    cache.state = state_read_(name);
    cache.state_known = true;
  }
  return cache.state;
}

std::string SetupSession::state_read_(const std::string &name) const {
  SetupProcedure *procedure = find_(name);
  SetupValues kept;
  if (procedure != nullptr && load_(name, procedure->info(), kept)) {
    std::string day;
    if (store_ != nullptr && store_->load(name, kSetupDay, procedure->info().version, day) && !day.empty())
      return "set " + day;
    return "set";
  }
  const auto found = defaults_.find(name);
  return found != defaults_.end() && !found->second.empty() ? "from YAML" : "not set";
}

void SetupSession::publish_state_(const std::string &name) {
  if (publisher_)
    publisher_(name, "setup_state", state(name));
}

void SetupSession::apply_kept(const std::string &name) {
  SetupProcedure *procedure = find_(name);
  if (procedure == nullptr || procedure->info().results.empty())
    return;
  procedure->use(values(name));
  publish_state_(name);
}

bool SetupSession::kept(const std::string &name) const {
  SetupProcedure *procedure = find_(name);
  SetupValues kept;
  return procedure != nullptr && load_(name, procedure->info(), kept);
}

bool SetupSession::begin(const std::string &name, const StepContext &context) {
  SetupProcedure *procedure = find_(name);
  if (procedure == nullptr || procedure->info().steps.empty() || !extension_.empty())
    return false;
  extension_ = name;
  step_ = 0;
  live_.clear();
  procedure->begin(context);
  changed_();
  return true;
}

bool SetupSession::command(const std::string &key, const std::string &value) {
  SetupProcedure *procedure = find_(extension_);
  if (procedure == nullptr)
    return false;
  const std::vector<SetupStepInfo> &steps = procedure->info().steps;
  if (step_ < steps.size())
    for (const SetupControl &control : steps[step_].controls)
      if (control.key == key && control.kind == SetupControl::Kind::SLIDER) {
        // A slider's value: wholly a finite number, bounded by its control (setup.h)
        const float number = text_float(value, NAN);
        if (std::isnan(number))
          return false;
        char text[24];
        std::snprintf(text, sizeof(text), "%g", double(std::fmin(control.max, std::fmax(control.min, number))));
        procedure->on_command(step_, key, text);
        return true;
      }
  procedure->on_command(step_, key, value);
  return true;
}

bool SetupSession::ready() const {
  SetupProcedure *procedure = find_(extension_);
  return procedure != nullptr && procedure->ready(step_);
}

bool SetupSession::next(const WallClock &clock) {
  SetupProcedure *procedure = find_(extension_);
  if (procedure == nullptr || !procedure->ready(step_))
    return false;
  const SetupInfo &info = procedure->info();
  if (step_ + 1 < info.steps.size()) {
    step_++;
    live_.clear();
    changed_();
    return true;
  }
  // The last step: applied. The result is kept under the procedure's version, then handed to the extension.
  if (!info.results.empty()) {
    const SetupValues result = procedure->result();
    if (store_ != nullptr) {
      for (const std::string &key : info.results) {
        const auto found = result.find(key);
        store_->save(extension_, setup_key(key), info.version, found != result.end() ? found->second : std::string());
      }
      char day[24] = "";
      if (clock.valid)
        std::snprintf(day, sizeof(day), "%04d-%02d-%02d", int(clock.year), int(clock.month), int(clock.day));
      store_->save(extension_, kSetupDay, info.version, day);
    }
    cache_.erase(extension_);
    procedure->use(result);
    publish_state_(extension_);
  }
  end_();
  return true;
}

bool SetupSession::cancel() {
  SetupProcedure *procedure = find_(extension_);
  if (procedure == nullptr)
    return false;
  if (!procedure->info().results.empty())
    procedure->use(values(extension_));
  end_();
  return true;
}

bool SetupSession::reset(const std::string &name) {
  SetupProcedure *procedure = find_(name);
  if (procedure == nullptr || extension_ == name)
    return false;
  if (procedure->info().results.empty())
    return true;
  if (store_ != nullptr) {
    for (const std::string &key : procedure->info().results)
      store_->erase(name, setup_key(key));
    store_->erase(name, kSetupDay);
  }
  cache_.erase(name);
  procedure->use(values(name));  // the YAML's values
  publish_state_(name);
  return true;
}

void SetupSession::end_() {
  extension_.clear();
  step_ = 0;
  live_.clear();
  changed_();
}

void SetupSession::on_step(const StepContext &context) {
  if (SetupProcedure *procedure = find_(extension_))
    procedure->on_step(step_, context, live_);
}

void SetupSession::render(Canvas &canvas) const {
  SetupProcedure *procedure = find_(extension_);
  if (procedure == nullptr || procedure->info().steps.empty()) {
    draw_setup(canvas, upper_text(extension_), step_, 0, "");
    return;
  }
  const SetupInfo &info = procedure->info();
  const size_t step = std::min<size_t>(step_, info.steps.size() - 1);
  draw_setup(canvas, info.title, step, info.steps.size(), info.steps[step].instruction);
}

}  // namespace zilloscope
