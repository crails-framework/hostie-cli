#pragma once
#include "../freebsd.hpp"

namespace MatomoWizard
{
  class FreeBSD : public FreeBSDWizard
  {
  public:
    bool is_installed() const { return HostieVariables::global->has_variable("matomo-source"); }
    int run();
  };
}
