#include "platforms.hpp"
#include "ubuntu.hpp"
#include "freebsd.hpp"

PlatformInstaller matomo_platform_installer()
{
  return PlatformInstaller()
    << ADD_PLATFORM("Ubuntu", "22.04", MatomoWizard::Ubuntu)
    << ADD_PLATFORM("FreeBSD", "14", MatomoWizard::FreeBSD);
}
