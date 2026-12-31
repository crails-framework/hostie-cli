#pragma once
#include <filesystem>

namespace MatomoWizard
{
  // Puts a Matomo release, and the plugin for sign-in through Keycloak, in
  // the source directory that `matomo create` copies.
  //
  //   MATOMO_VERSION    release to download from builds.matomo.org
  //   MATOMO_ARCHIVE    a release archive you already have and trust
  //   MATOMO_DIRECTORY  source directory (/opt/hostie/matomo-src)
  bool install_source();
}
