#pragma once
// Registry of the types a device can use: screens, notification screens, modes, effects and the views of each mode
// type. Every component registers its types explicitly (a <component>_register(Registry &) function, called by the
// ESPHome binding and by the configuration generated for the simulator and the mirrors), never from a static
// initialiser, which a linker may drop. A type is created from its name and its options (params.h).
//
// The extensions (extension.h) are registered the same way, by name, each by the component that brings it; the
// icons (icon.h) by the display's generated configuration, the ones its YAML uses, for the types to find by name.
//
// The sizes a type accepts are checked by the ESPHome schema only (esphome config): the device, the simulator and the
// mirrors are always given a configuration that passed it.
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "../zilloscope_gfx/icon.h"
#include "effect.h"
#include "extension.h"
#include "mode.h"
#include "params.h"
#include "screen.h"

namespace zilloscope {

class Registry;

class FactoriesBase {
 public:
  virtual ~FactoriesBase() = default;
};

template<class T> class Factories : public FactoriesBase {
 public:
  using Make = std::unique_ptr<T> (*)(const Params &params, Registry &registry);

  // False if the type is already registered: the first one stays (two components bringing the same type name).
  bool add(const std::string &type, Make make) { return entries_.emplace(type, make).second; }
  // The factory of most types: C built from the type's options when it takes them (C(params)), else with none (C()).
  template<class C> bool add(const std::string &type) { return add(type, &build<C>); }
  bool has(const std::string &type) const { return entries_.count(type) != 0; }
  // nullptr if the type is unknown.
  std::unique_ptr<T> make(const std::string &type, const Params &params, Registry &registry) const {
    auto it = entries_.find(type);
    return it == entries_.end() ? nullptr : it->second(params, registry);
  }
  std::vector<std::string> types() const {
    std::vector<std::string> names;
    for (const auto &entry : entries_)
      names.push_back(entry.first);
    return names;
  }

 private:
  template<class C> static std::unique_ptr<T> build(const Params &params, Registry &) {
    static_assert(std::is_base_of<T, C>::value, "add<C>: C must derive from the registered kind");
    if constexpr (std::is_constructible<C, const Params &>::value) {
      return std::unique_ptr<T>(new C(params));
    } else {
      return std::unique_ptr<T>(new C());
    }
  }

  std::map<std::string, Make> entries_;
};

class Registry {
 public:
  Registry() = default;
  Registry(const Registry &) = delete;
  Registry &operator=(const Registry &) = delete;

  Factories<Screen> &screens() { return screens_; }
  Factories<NotificationScreen> &notifications() { return notifications_; }
  Factories<Mode> &modes() { return modes_; }
  Factories<Effect> &effects() { return effects_; }
  Factories<Extension> &extensions() { return extensions_; }
  IconTable &icons() { return icons_; }
  const IconTable &icons() const { return icons_; }
  // Views of a mode type: V declares `static constexpr const char *kViewKind` (e.g. "clock" for ClockView).
  template<class V> Factories<V> &views() {
    std::unique_ptr<FactoriesBase> &slot = views_[V::kViewKind];
    if (!slot)
      slot.reset(new Factories<V>());
    return static_cast<Factories<V> &>(*slot);  // the kind names the type: no RTTI needed
  }

 private:
  Factories<Screen> screens_;
  Factories<NotificationScreen> notifications_;
  Factories<Mode> modes_;
  Factories<Effect> effects_;
  Factories<Extension> extensions_;
  IconTable icons_;
  std::map<std::string, std::unique_ptr<FactoriesBase>> views_;
};

// Registers a mode type drawn by a view of the project (ViewT, chosen by its "view" option): none without its view (a
// configuration that passed the schema always names one). ModeT is built from the view, as ModeT(view),
// ModeT(view, params), or ModeT(view, params, icons) for one that looks icons up (the tiles).
template <class ModeT, class ViewT> bool add_view_mode(Registry &registry, const std::string &type) {
  return registry.modes().add(type, [](const Params &params, Registry &registry) -> std::unique_ptr<Mode> {
    std::unique_ptr<ViewT> view = registry.views<ViewT>().make(param_text(params, "view"), params, registry);
    if (!view)
      return nullptr;
    if constexpr (std::is_constructible<ModeT, std::unique_ptr<ViewT>, const Params &, const IconTable &>::value)
      return std::unique_ptr<Mode>(new ModeT(std::move(view), params, registry.icons()));
    else if constexpr (std::is_constructible<ModeT, std::unique_ptr<ViewT>, const Params &>::value)
      return std::unique_ptr<Mode>(new ModeT(std::move(view), params));
    else
      return std::unique_ptr<Mode>(new ModeT(std::move(view)));
  });
}

}  // namespace zilloscope
