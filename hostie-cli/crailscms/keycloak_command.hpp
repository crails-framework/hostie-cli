#pragma once
#include "../keycloak/command.hpp"
#include "../service.hpp"
#include "live_instance_command.hpp"

namespace CrailsCms
{
  // Needs a CrailsCMS built with OpenID Connect support
  class KeycloakCommand : public ::Keycloak::Command<CrailsCms::LiveInstanceCommand>
  {
    typedef ::Keycloak::Command<CrailsCms::LiveInstanceCommand> Super;
  public:
    void options_description(boost::program_options::options_description& options) const override
    {
      Super::options_description(options);
      options.add_options()
        ("default-role", boost::program_options::value<std::string>()->default_value("editor"), "role of new accounts: editor, author, member, visitor or admin");
    }

  protected:
    std::vector<std::string> redirect_paths() const override
    {
      return {"/auth/oidc/callback"};
    }

    bool configure(const Crails::Keycloak::Server& server, const Crails::Keycloak::Application& application) override
    {
      environment.set_variables({
        {"OIDC_ISSUER",        server.issuer()},
        {"OIDC_CLIENT_ID",     application.client_id},
        {"OIDC_CLIENT_SECRET", application.secret},
        {"OIDC_REDIRECT_URL",  "https://" + domains().front() + redirect_paths().front()},
        {"OIDC_EMAIL_CLAIM",   "preferred_username"},
        {"OIDC_DEFAULT_ROLE",  options["default-role"].as<std::string>()}
      });
      return environment.save() && restart();
    }

    bool unconfigure() override
    {
      environment.set_variable("OIDC_ISSUER", "");
      return environment.save() && restart();
    }

  private:
    bool restart()
    {
      SystemService service;

      service.app_name = environment.get_project_name();
      return service.restart();
    }
  };
}
