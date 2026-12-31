#include "keycloak_command.hpp"
#include "maintenance.hpp"
#include <filesystem>
#include <iostream>
#include <sstream>

using namespace std;
using namespace Matomo;

static const char* callback_path = "/index.php?module=LoginOIDC&action=callback&provider=oidc";

vector<string> KeycloakCommand::redirect_paths() const
{
  return {callback_path};
}

bool KeycloakCommand::configure(const Crails::Keycloak::Server& server, const Crails::Keycloak::Application& application)
{
  const filesystem::path plugin = filesystem::path(environment.get_variable("VAR_DIRECTORY")) / "plugins" / "LoginOIDC";
  const string endpoints = server.issuer() + "/protocol/openid-connect";
  ostringstream script;

  if (!filesystem::is_directory(plugin))
  {
    cerr << "the LoginOIDC plugin is missing from " << plugin << " (`wizard matomo` installs it in the sources)" << endl;
    return false;
  }
  if (!console(environment, "plugin:activate LoginOIDC") || !console(environment, "core:update --yes > /dev/null"))
    return false;
  script << "$settings = new \\Piwik\\Plugins\\LoginOIDC\\SystemSettings();\n";
  const vector<pair<string, string>> values{
    {"authorizeUrl",        endpoints + "/auth"},
    {"tokenUrl",            endpoints + "/token"},
    {"userinfoUrl",         endpoints + "/userinfo"},
    {"endSessionUrl",       endpoints + "/logout"},
    // accounts are matched on the username of keycloak: name@domain
    {"userinfoId",          "preferred_username"},
    {"clientId",            application.client_id},
    {"clientSecret",        application.secret},
    {"scope",               "openid profile email"},
    {"authenticationName",  "Single sign-on"},
    {"redirectUriOverride", "https://" + domains().front() + callback_path}
  };
  for (const auto& [name, value] : values)
    script << "$settings->" << name << "->setValue(" << php_string(value) << ");\n";
  script
    << "$settings->autoLinking->setValue(true);\n"
    << "$settings->allowSignup->setValue(false);\n"
    << "$settings->save();\n";
  return run_in_matomo(environment, script.str());
}

bool KeycloakCommand::unconfigure()
{
  return console(environment, "plugin:deactivate LoginOIDC");
}
