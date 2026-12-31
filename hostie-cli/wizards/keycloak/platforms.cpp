#include "platforms.hpp"
#include "ubuntu.hpp"
#include "freebsd.hpp"

PlatformInstaller keycloak_platform_installer()
{
  return PlatformInstaller()
    << ADD_PLATFORM("Ubuntu", "22.04", KeycloakWizard::Ubuntu)
    << ADD_PLATFORM("FreeBSD", "14", KeycloakWizard::FreeBSD);
}
