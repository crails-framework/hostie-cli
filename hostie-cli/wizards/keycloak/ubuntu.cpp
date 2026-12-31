#include "ubuntu.hpp"
#include "setup.hpp"
#include "../mysql/ubuntu.hpp"
#include "../../hostie_variables.hpp"
#include "../../system.hpp"
#include <crails/cli/process.hpp>
#include <crails/read_file.hpp>
#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace std;
using namespace KeycloakWizard;
namespace fs = std::filesystem;

static string keycloak_version()
{
  const char* version = getenv("KEYCLOAK_VERSION");

  return version ? version : "26.8.4";
}

static fs::path keycloak_home()
{
  const char* directory = getenv("KEYCLOAK_DIRECTORY");

  return directory ? directory : "/opt/keycloak";
}

bool Ubuntu::is_installed() const
{
  return HostieVariables::global->has_variable("keycloak-url");
}

bool Ubuntu::download(const fs::path& home)
{
  const string version = keycloak_version();
  const string name = "keycloak-" + version;
  const string url = "https://github.com/keycloak/keycloak/releases/download/" + version + '/' + name + ".tar.gz";
  const fs::path archive = "/var/tmp/" + name + ".tar.gz";
  const fs::path target = home.parent_path() / name;
  string checksum_file;

  if (!fs::exists(target))
  {
    if (!download_file(url, archive) || !download_file(url + ".sha1", archive.string() + ".sha1"))
      return false;
    if (!Crails::read_file(archive.string() + ".sha1", checksum_file)
        || !checksum("sha1sum", archive, string_view(checksum_file).substr(0, 40)))
      return false;
    if (!Crails::run_command("tar xzf " + archive.string() + " -C " + home.parent_path().string()))
      return false;
    fs::remove(archive);
    fs::remove(archive.string() + ".sha1");
  }
  error_code error;
  if (fs::is_symlink(home))
    fs::remove(home);
  fs::create_directory_symlink(target, home, error);
  if (error)
  {
    cerr << "could not link " << home << " to " << target << ": " << error.message() << endl;
    return false;
  }
  // `kc.sh build` writes into the distribution
  return Crails::run_command("chown -R keycloak:keycloak " + target.string());
}

bool Ubuntu::start_service(const fs::path& home) const
{
  ofstream stream("/etc/systemd/system/keycloak.service");

  stream
    << "# managed by hostie-cli\n"
    << "[Unit]\n"
    << "Description=Keycloak\n"
    << "After=network-online.target mysql.service\n"
    << "Wants=network-online.target\n\n"
    << "[Service]\n"
    << "User=keycloak\n"
    << "Group=keycloak\n"
    << "ExecStart=" << (home / "bin" / "kc.sh").string() << " start --optimized\n"
    << "SuccessExitStatus=143\n"
    << "Restart=on-failure\n\n"
    << "[Install]\n"
    << "WantedBy=multi-user.target\n";
  stream.close();
  return stream.good()
    && Crails::run_command("systemctl daemon-reload")
    && Crails::run_command("systemctl enable keycloak")
    && Crails::run_command("systemctl restart keycloak");
}

int Ubuntu::run()
{
  Setup setup;

  setup.home = keycloak_home();
  if (!setup.load())
    return -1;
  if (!HostieVariables::global->has_variable("web-user"))
  {
    cerr << "install the web server first (`wizard nginx`)" << endl;
    return -1;
  }
  requirements = {"openjdk-21-jre-headless", "curl", "tar", "sudo"};
  if (!require_wizard<UbuntuMysqlWizard>() || !install_requirements())
  {
    cerr << "failed to install required packages" << endl;
    return -1;
  }
  if (setup.prepare_user()
      && download(setup.home)
      && setup.configure()
      && Crails::run_command("sudo -u keycloak " + (setup.home / "bin" / "kc.sh").string() + " build")
      && setup.create_bootstrap_account()
      && start_service(setup.home)
      && setup.configure_realm())
    return 0;
  return -1;
}
