#pragma once
#include <crails/keycloak/admin.hpp>
#include <optional>
#include <string>
#include <vector>

class InstanceEnvironment;

// What the `keycloak` commands of the application types have in common. They
// are available when `keycloak-url` is set in the hostie rc file:
//   keycloak-url:https://<client>:<secret>@<host>/realms/<realm>
namespace Keycloak
{
  bool configured();
  Crails::Keycloak::Admin connect();

  // Registers the instance as a client of Keycloak (or updates it), and
  // records its identifier in the instance's environment.
  Crails::Keycloak::Application register_instance(
    Crails::Keycloak::Admin&,
    InstanceEnvironment&,
    const std::vector<std::string>& domains,
    const std::vector<std::string>& redirect_paths
  );

  // To be called when an instance is removed
  void forget_instance(const InstanceEnvironment&);
}
