#pragma once
#include "../keycloak/command.hpp"
#include "live_instance_command.hpp"

namespace Matomo
{
  // Sign-in through keycloak, with the LoginOIDC plugin. It does not create
  // accounts: `matomo user --login <name@domain>` gives them their websites.
  class KeycloakCommand : public ::Keycloak::Command<Matomo::LiveInstanceCommand>
  {
  protected:
    std::vector<std::string> redirect_paths() const override;
    bool configure(const Crails::Keycloak::Server&, const Crails::Keycloak::Application&) override;
    bool unconfigure() override;
  };
}
