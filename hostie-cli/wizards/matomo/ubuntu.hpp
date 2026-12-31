#pragma once
#include "../ubuntu.hpp"

namespace MatomoWizard
{
  class Ubuntu : public UbuntuWizard
  {
  public:
    bool is_installed() const { return HostieVariables::global->has_variable("matomo-source"); }
    int run();
  };
}
