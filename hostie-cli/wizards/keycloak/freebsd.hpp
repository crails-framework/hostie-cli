#pragma once
#include "../freebsd.hpp"

namespace KeycloakWizard
{
  class FreeBSD : public FreeBSDWizard
  {
  public:
    bool is_installed() const;
    int run();
  };
}
