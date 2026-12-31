#pragma once
#include "integration.hpp"
#include "../live_instance_command.hpp"
#include <crails/utils/random_string.hpp>
#include <iostream>

namespace Keycloak
{
  // `hostie-cli <type> keycloak --name <instance>`
  template<typename PARENT>
  class Command : public PARENT
  {
  public:
    std::string_view description() const override
    {
      return "sets up sign-in through keycloak for an instance";
    }

    void options_description(boost::program_options::options_description& options) const override
    {
      using namespace std;
      options.add_options()
        ("name,n", boost::program_options::value<string>(), "instance name")
        ("domain,x", boost::program_options::value<vector<string>>()->multitoken(), "domain names (defaults to the instance's)")
        ("remove", "unregister the instance from keycloak and go back to local accounts");
    }

    int run() override
    {
      try
      {
        if (this->options.count("remove"))
        {
          if (!unconfigure())
            return 2;
          forget_instance(this->environment);
          this->environment.set_variable("KEYCLOAK_CLIENT_ID", "");
          return this->environment.save() ? 0 : 2;
        }
        return setup();
      }
      catch (const std::exception& error)
      {
        std::cerr << error.what() << std::endl;
        return 2;
      }
    }

  protected:
    virtual std::vector<std::string> redirect_paths() const = 0;
    virtual bool configure(const Crails::Keycloak::Server&, const Crails::Keycloak::Application&) = 0;
    virtual bool unconfigure() = 0;

    std::vector<std::string> domains() const
    {
      return this->options.count("domain")
        ? this->options["domain"].template as<std::vector<std::string>>()
        : this->domain_names();
    }

    int setup()
    {
      const std::vector<std::string> names = domains();

      if (names.empty())
      {
        std::cerr << "no domain name is known for this instance: use --domain" << std::endl;
        return 1;
      }
      Crails::Keycloak::Admin admin = connect();
      const bool registered_before = !this->environment.get_variable("KEYCLOAK_CLIENT_ID").empty();
      const auto application = register_instance(admin, this->environment, names, redirect_paths());

      if (!configure(admin.get_server(), application))
      {
        std::cerr << "the instance could not be configured" << std::endl;
        if (!registered_before)
        {
          this->environment.set_variable("KEYCLOAK_CLIENT_ID", "");
          this->environment.save();
        }
        return 2;
      }
      std::cout << "Users granted access to `" << application.client_id << "` in keycloak can now sign in." << std::endl;
      return 0;
    }
  };
}
