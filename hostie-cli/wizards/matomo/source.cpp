#include "source.hpp"
#include "../wizard.hpp"
#include "../../isolation.hpp"
#include <crails/cli/process.hpp>
#include <crails/read_file.hpp>
#include <cstdlib>
#include <iostream>
#include <unistd.h>

using namespace std;
namespace fs = std::filesystem;

static const char* matomo_version = "5.14.4";
// the key Matomo releases are signed with
static const char* matomo_key = "814E346FA01A20DBB04B6807B5DBD5925590A237";
static const char* plugin_version = "5.0.0";
static const char* plugin_checksum = "265433ec2cc526b627e3bb124c76c3521309d2a8becce06db95d89ce65a60bb2";

static string setting(const char* name, const string& fallback)
{
  const char* value = getenv(name);

  return value ? string(value) : fallback;
}

static bool download_release(const WizardBase& wizard, const fs::path& directory, fs::path& archive)
{
  const string name = "matomo-" + setting("MATOMO_VERSION", matomo_version) + ".tar.gz";
  const string url = "https://builds.matomo.org/" + name;
  const fs::path keyring = directory / "gpg";
  const fs::path status = directory / "status";
  const string gpg = "gpg --homedir " + keyring.string() + " --batch --quiet ";
  string result;
  error_code error;

  archive = directory / name;
  if (!wizard.download_file(url, archive)
      || !wizard.download_file(url + ".asc", archive.string() + ".asc")
      || !wizard.download_file("https://builds.matomo.org/signature.asc", directory / "key.asc"))
    return false;
  fs::create_directory(keyring, error);
  fs::permissions(keyring, fs::perms::owner_all, error);
  if (!Crails::run_command(gpg + "--import " + (directory / "key.asc").string()))
    return false;
  // the status file names the key that made the signature
  if (!Crails::run_command(gpg + "--status-file " + status.string() + " --verify " + archive.string() + ".asc " + archive.string())
      || !Crails::read_file(status.string(), result)
      || result.find("VALIDSIG ") == string::npos
      || result.find(matomo_key) == string::npos)
  {
    cerr << name << " does not have a valid signature from " << matomo_key << endl;
    return false;
  }
  return true;
}

bool MatomoWizard::install_source()
{
  const fs::path target = fs::weakly_canonical(setting("MATOMO_DIRECTORY", "/opt/hostie/matomo-src"));
  WizardBase wizard;
  char pattern[] = "/var/tmp/hostie-matomo-XXXXXX";
  error_code error;

  if (!mkdtemp(pattern))
  {
    cerr << "could not create a temporary directory" << endl;
    return false;
  }

  const fs::path directory = pattern;
  const fs::path plugin_archive = directory / "LoginOIDC.tar.gz";
  const fs::path release = directory / "matomo";
  const fs::path plugin = release / "plugins" / "LoginOIDC";
  fs::path archive = setting("MATOMO_ARCHIVE", "");
  const auto build = [&]() -> bool
  {
    if (archive.empty() && !download_release(wizard, directory, archive))
      return false;
    if (!Crails::run_command("tar xzf " + archive.string() + " -C " + directory.string()))
      return false;
    if (!fs::exists(release / "console") || !fs::is_directory(release / "vendor"))
    {
      cerr << archive << " is not a matomo release" << endl;
      return false;
    }
    if (!wizard.download_file(
          string("https://github.com/dominik-th/matomo-plugin-LoginOIDC/archive/refs/tags/") + plugin_version + ".tar.gz",
          plugin_archive)
        || !wizard.checksum_sha256(plugin_archive, plugin_checksum))
      return false;
    fs::create_directories(plugin, error);
    if (!Crails::run_command("tar xzf " + plugin_archive.string() + " --strip-components=1 -C " + plugin.string()))
      return false;
    // instances already made keep their own copy
    fs::create_directories(target.parent_path(), error);
    fs::remove_all(target, error);
    return Crails::run_command("mv " + release.string() + ' ' + target.string())
      && Isolation::publish_shared_source(target);
  };
  const bool success = build();

  fs::remove_all(directory, error);
  if (success)
  {
    HostieVariables::global->variable("matomo-source", target.string());
    HostieVariables::global->save();
    cout << "Matomo sources are in " << target << ". Create the instance with `matomo create`." << endl;
  }
  return success;
}
