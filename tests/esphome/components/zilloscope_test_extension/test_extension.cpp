#include "test_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope_test {

void TestExtension::on_control(const std::string &key, const std::string &value) {
  if (key == "threshold")
    threshold_ = value;
  if (key != "level")
    return;
  publish("level", value);
  publish("echo", "level " + value);
}

bool TestExtension::on_service(const std::string &service, const zilloscope::ServiceArgs &args) {
  if (service != "test_echo")
    return false;
  auto text = args.find("text");
  const std::string echo = text == args.end() ? std::string() : text->second;
  publish("echo", echo);
  publish("echo_length", std::to_string(echo.size()));
  return true;
}

TestProcedure::TestProcedure() {
  info_.title = "TEST";
  info_.results = {"offset"};
  zilloscope::SetupStepInfo press;
  press.instruction = "PRESS THE BUTTON";
  press.values.push_back({"presses", "Presses", ""});
  zilloscope::SetupControl button;
  button.key = "mark";
  button.label = "Press";
  press.controls.push_back(button);
  zilloscope::SetupStepInfo offset;
  offset.instruction = "SET THE OFFSET";
  zilloscope::SetupControl slider;
  slider.kind = zilloscope::SetupControl::Kind::SLIDER;
  slider.key = "offset";
  slider.label = "Offset";
  slider.min = 0;
  slider.max = 10;
  slider.step = 1;
  offset.controls.push_back(slider);
  info_.steps = {press, offset};
}

void TestProcedure::begin(const zilloscope::StepContext &) {
  presses_ = 0;
  offset_ = used_;
}

void TestProcedure::on_step(size_t index, const zilloscope::StepContext &, zilloscope::SetupValues &live) {
  if (index == 0)
    live["presses"] = std::to_string(presses_);
  else
    live["offset"] = offset_;  // where the slider starts
}

void TestProcedure::on_command(size_t index, const std::string &key, const std::string &value) {
  if (index == 0 && key == "mark")
    presses_++;
  else if (index == 1 && key == "offset")
    offset_ = value;
}

void TestProcedure::use(const zilloscope::SetupValues &kept) {
  const auto found = kept.find("offset");
  used_ = found != kept.end() ? found->second : "0";
}

void test_extension_register(zilloscope::Registry &registry) {
  registry.extensions().add<TestExtension>("test");
}

}  // namespace zilloscope_test
