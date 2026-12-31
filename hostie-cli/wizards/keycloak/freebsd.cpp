#include "freebsd.hpp"
#include "setup.hpp"
#include "../mysql/freebsd.hpp"
#include "../../hostie_variables.hpp"
#include <crails/cli/process.hpp>
#include <cstdlib>
#include <iostream>

using namespace std;
using namespace KeycloakWizard;

bool FreeBSD::is_installed() const
{
  return HostieVariables::global->has_variable("keycloak-url");
}

// Installed from the net/keycloak port, which provides the user and the service
int FreeBSD::run()
{
  Setup setup;

  setup.home = "/usr/local/share/java/keycloak";
  if (!setup.load())
    return -1;
  if (!HostieVariables::global->has_variable("web-user"))
  {
    cerr << "install the web server first (`wizard nginx`)" << endl;
    return -1;
  }
  requirements = {"openjdk21", "keycloak", "sudo"};
  if (!require_wizard<FreeBSDMysqlWizard>() || !install_requirements())
  {
    cerr << "failed to install required packages" << endl;
    return -1;
  }
  setenv("JAVA_HOME", "/usr/local/openjdk21", 1);
  if (setup.configure()
      && Crails::run_command("sysrc keycloak_java_home=/usr/local/openjdk21")
      && Crails::run_command("sysrc keycloak_enable=YES")
      && Crails::run_command("sysrc keycloak_flags=\"start --optimized\"")
      && Crails::run_command("service keycloak build")
      && setup.create_bootstrap_account()
      && Crails::run_command("service keycloak restart")
      && setup.configure_realm())
    return 0;
  return -1;
}
