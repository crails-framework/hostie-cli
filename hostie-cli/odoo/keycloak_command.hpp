#pragma once
#include "../keycloak/command.hpp"
#include "live_instance_command.hpp"

namespace Odoo
{
  class KeycloakCommand : public ::Keycloak::Command<Odoo::LiveInstanceCommand>
  {
    typedef ::Keycloak::Command<Odoo::LiveInstanceCommand> Super;
  public:
    void options_description(boost::program_options::options_description& options) const override;
    int run() override;

  protected:
    std::vector<std::string> redirect_paths() const override;
    bool configure(const Crails::Keycloak::Server&, const Crails::Keycloak::Application&) override;
    bool unconfigure() override;

  private:
    int grant(const std::string& login, const std::string& role = "");
    bool revoke(const std::string& login);
    bool install_module();
    bool run_odoo(std::vector<std::string> arguments, const std::string& input = "") const;
    bool run_script(const std::string& script) const;
  };
}
