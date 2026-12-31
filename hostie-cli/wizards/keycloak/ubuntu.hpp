#pragma once
#include "../ubuntu.hpp"

namespace KeycloakWizard
{
  class Ubuntu : public UbuntuWizard
  {
  public:
    bool is_installed() const;
    int run();
  private:
    bool download(const std::filesystem::path& home);
    bool start_service(const std::filesystem::path& home) const;
  };
}
