// fromdust - ReXGlue Recompiled Project

#include <rex/app/title_app.h>
#include <rex/settings_registry.h>

#include "generated/default/fromdust_init.h"

class FromdustApp : public rex::app::TitleApp {
 public:
  FromdustApp() : TitleApp("fromdust", GetRecompiledModule()) {}

  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    // The player's package is the full game: with the default mask 0 the title runs as its
    // trial ("Unlock full game" in the main menu). Title layer: the config file and the
    // command line can still change it.
    return settings.SetText(rex::SettingLayer::kTitle, "kernel.license_mask", "1");
  }
};

REX_TITLE_APP(FromdustApp)
