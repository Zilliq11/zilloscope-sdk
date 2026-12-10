#include "core_entities.h"

#include <cstdlib>
#include <cstring>

#include "controller.h"
#include "types.h"

namespace zilloscope {

namespace {
constexpr const char kButtonSuffix[] = "_button";
constexpr size_t kButtonSuffixLength = sizeof(kButtonSuffix) - 1;
}  // namespace

bool CoreEntities::control(const std::string &key, const std::string &value) {
  if (key == "brightness_number") {
    if (hooks_.brightness)
      hooks_.brightness(std::strtof(value.c_str(), nullptr));
    return true;
  }
  if (key == "display_switch") {
    if (hooks_.display)
      hooks_.display(value == "true");
    return true;
  }
  if (key == "item_rotation_switch")
    return controller_.call("item_rotation", {{"on", value}});
  if (key == "notification_text") {
    notification_text_ = value;
    return true;
  }
  if (key == "notification_type") {
    for (size_t i = 0; i < kNotificationTypeCount; i++)
      if (value == kNotificationTypeNames[i])
        notification_type_ = i;
    return true;
  }
  if (key == "notification_button") {
    if (notification_text_.empty())
      return false;
    return controller_.call("notify", {{"type", std::to_string(kNotificationTypeValues[notification_type_])},
                                       {"content", notification_text_}});
  }
  if (key.size() > kButtonSuffixLength &&
      key.compare(key.size() - kButtonSuffixLength, kButtonSuffixLength, kButtonSuffix) == 0)
    return controller_.call(key.substr(0, key.size() - kButtonSuffixLength), {});
  return false;
}

const char *CoreEntities::notification_type() const { return kNotificationTypeNames[notification_type_]; }

const char *CoreEntities::sensor_of(const char *state_key) {
  static const char *const kSensors[][2] = {{"mode", "mode_sensor"},
                                            {"effect", "effect_sensor"},
                                            {"display", "display_state_sensor"},
                                            {"notification", "display_notification_sensor"},
                                            {"item", "item_sensor"},
                                            {"item_rotation", "item_rotation_switch"}};
  for (const auto &sensor : kSensors)
    if (std::strcmp(state_key, sensor[0]) == 0)
      return sensor[1];
  return nullptr;
}

}  // namespace zilloscope
