#pragma once
#include "live_instance_command.hpp"

namespace Matomo
{
  // Accounts and what they see. With Keycloak, the login is the username there.
  class UserCommand : public Matomo::LiveInstanceCommand
  {
  public:
    std::string_view description() const override
    {
      return "creates a user, gives it access to websites, or takes it back";
    }

    void options_description(boost::program_options::options_description& options) const override;
    int run() override;
  };

  class WebsiteCommand : public Matomo::LiveInstanceCommand
  {
  public:
    std::string_view description() const override
    {
      return "lists the measured websites, or adds one (--url)";
    }

    void options_description(boost::program_options::options_description& options) const override;
    int run() override;
  };
}
