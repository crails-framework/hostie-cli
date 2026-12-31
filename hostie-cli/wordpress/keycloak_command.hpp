#pragma once
#include "../keycloak/command.hpp"
#include "live_instance_command.hpp"

namespace Wordpress
{
  class KeycloakCommand : public ::Keycloak::Command<Wordpress::LiveInstanceCommand>
  {
    typedef ::Keycloak::Command<Wordpress::LiveInstanceCommand> Super;
  public:
    void options_description(boost::program_options::options_description& options) const override;
    int run() override;

  protected:
    std::vector<std::string> redirect_paths() const override;
    bool configure(const Crails::Keycloak::Server&, const Crails::Keycloak::Application&) override;
    bool unconfigure() override;

  private:
    bool install_plugin();
    bool install_site(const std::string& domain);
    bool run_script(const std::string& script) const;
  };
}
