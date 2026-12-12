#include "light_setup.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope/extension.h"

namespace zilloscope {

namespace {

float decades(float lux) { return std::log10(std::max(0.0f, lux) + 1.0f); }

std::string number(float value) {
  char text[24];
  std::snprintf(text, sizeof(text), "%g", double(std::round(value * 10.0f) / 10.0f));
  return text;
}

}  // namespace

std::string curve_points_text(const std::vector<CurvePoint> &points) {
  std::string out;
  for (const CurvePoint &p : points)
    out += (out.empty() ? "" : ",") + number(p.lux) + ":" + number(p.percent);
  return out;
}

bool parse_curve_points(const std::string &text, std::vector<CurvePoint> &points) {
  // The YAML curve's form without its other settings: the curve's parser reads them, given defaults
  AutoBrightness parsed;
  if (text.empty() || !parse_auto_brightness(text + ";0;0;0", parsed))
    return false;
  points.clear();
  for (int i = 0; i < parsed.count; i++)
    points.push_back({parsed.lux[i], parsed.percent[i]});
  return true;
}

void keep_curve_point(std::vector<CurvePoint> &points, CurvePoint point) {
  point.lux = std::max(0.0f, point.lux);
  point.percent = std::min(100.0f, std::max(0.0f, point.percent));
  // The close ones and the contradicted ones go
  points.erase(std::remove_if(points.begin(), points.end(),
                              [&](const CurvePoint &p) {
                                return std::fabs(decades(p.lux) - decades(point.lux)) < kNear ||
                                       (p.lux < point.lux && p.percent > point.percent) ||
                                       (p.lux > point.lux && p.percent < point.percent);
                              }),
               points.end());
  // Full: the nearest gives way
  if (points.size() >= size_t(AutoBrightness::kMaxPoints)) {
    auto nearest = std::min_element(points.begin(), points.end(), [&](const CurvePoint &a, const CurvePoint &b) {
      return std::fabs(decades(a.lux) - decades(point.lux)) < std::fabs(decades(b.lux) - decades(point.lux));
    });
    points.erase(nearest);
  }
  points.insert(std::upper_bound(points.begin(), points.end(), point,
                                 [](const CurvePoint &a, const CurvePoint &b) { return a.lux < b.lux; }),
                point);
}

LightProcedure::LightProcedure(const AutoBrightness &yaml) : yaml_(yaml), curve_(yaml) {
  info_.title = "LIGHT";
  info_.version = 1;
  info_.results = {"points"};
  SetupStepInfo step;
  step.instruction = "SET THE BRIGHTNESS FOR THIS LIGHT, KEEP IT";
  step.values = {{"lux", "Light", "lx"}, {"brightness", "Brightness", "%"}, {"points", "Curve", ""}};
  SetupControl slider;
  slider.kind = SetupControl::Kind::SLIDER;
  slider.key = "brightness";
  slider.label = "Brightness";
  slider.min = 1;
  slider.max = 100;
  slider.step = 1;
  SetupControl keep;
  keep.key = "keep";
  keep.label = "Keep this point";
  step.controls = {slider, keep};
  info_.steps = {step};
}

std::vector<CurvePoint> LightProcedure::points_of(const AutoBrightness &curve) {
  std::vector<CurvePoint> points;
  for (int i = 0; i < curve.count; i++)
    points.push_back({curve.lux[i], curve.percent[i]});
  return points;
}

void LightProcedure::begin(const StepContext &context) {
  points_ = points_of(curve_);
  session_ = true;
  kept_one_ = moved_ = false;
  lux_ = context.raw.lux;
  preview_ = auto_brightness_curve(curve_, lux_);  // 100 without a curve
}

void LightProcedure::on_step(size_t index, const StepContext &context, SetupValues &live) {
  last_step_ = context.step;
  const bool present = (context.present & capability_bit(Capability::LIGHT)) != 0;
  if (present)
    lux_ = context.raw.lux;
  if (!moved_ && !points_.empty()) {  // until the slider moves: what the curve learned so far asks for here
    AutoBrightness session = curve_;
    session.count = 0;
    for (const CurvePoint &p : points_) {
      session.lux[session.count] = p.lux;
      session.percent[session.count++] = p.percent;
    }
    preview_ = auto_brightness_curve(session, lux_);
  }
  live["lux"] = present ? number(lux_) : "-";
  live["brightness"] = number(std::round(preview_));
  live["points"] = points_.empty() ? "-" : curve_points_text(points_);
}

void LightProcedure::on_command(size_t index, const std::string &key, const std::string &value) {
  if (key == "brightness") {  // within its slider's bounds (setup.h)
    preview_ = std::strtof(value.c_str(), nullptr);
    moved_ = true;
  } else if (key == "keep") {
    keep_curve_point(points_, {lux_, std::round(preview_)});
    kept_one_ = true;
    moved_ = false;
  }
}

bool LightProcedure::ready(size_t index) const { return kept_one_ && points_.size() >= 2; }

SetupValues LightProcedure::result() const { return {{"points", curve_points_text(points_)}}; }

void LightProcedure::use(const SetupValues &kept) {
  session_ = false;
  curve_number_++;
  curve_ = yaml_;
  std::vector<CurvePoint> points;
  const auto found = kept.find("points");
  if (found == kept.end() || !parse_curve_points(found->second, points) || points.size() < 2)
    return;
  if (yaml_.count == 0)
    curve_ = AutoBrightness();  // the YAML's defaults: smoothing 10 s, hysteresis 5 %, no floor
  curve_.count = 0;
  for (const CurvePoint &p : points) {
    curve_.lux[curve_.count] = p.lux;
    curve_.percent[curve_.count++] = p.percent;
  }
}

}  // namespace zilloscope
