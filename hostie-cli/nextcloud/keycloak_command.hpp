#pragma once
#include "../keycloak/command.hpp"
#include "live_instance_command.hpp"

namespace NextCloud
{
  class KeycloakCommand : public ::Keycloak::Command<NextCloud::LiveInstanceCommand>
  {
    typedef ::Keycloak::Command<NextCloud::LiveInstanceCommand> Super;
  public:
    void options_description(boost::program_options::options_description& options) const override;
    int run() override;

  protected:
    std::vector<std::string> redirect_paths() const override;
    bool configure(const Crails::Keycloak::Server&, const Crails::Keycloak::Application&) override;
    bool unconfigure() override;

  private:
    bool secure_admin_account();
    int set_role(const std::string& login);
    bool set_enabled(const std::string& login, bool enabled);
  };
}
