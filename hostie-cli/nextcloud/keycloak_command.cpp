#include "keycloak_command.hpp"
#include "maintenance.hpp"
#include "../php.hpp"
#include "../hostie_variables.hpp"
#include <sstream>

using namespace std;
using namespace NextCloud;

static const char* provider_name = "keycloak";

void KeycloakCommand::options_description(boost::program_options::options_description& options) const
{
  Super::options_description(options);
  options.add_options()
    ("revoke", boost::program_options::value<string>(), "disable an account, ending its sessions and app passwords")
    ("restore", boost::program_options::value<string>(), "enable an account again")
    ("make-admin", boost::program_options::value<string>(), "make a user administrator (after their first sign-in)")
    ("set-role", boost::program_options::value<string>(), "give a user the --role (after their first sign-in)")
    ("role", boost::program_options::value<string>(), "admin or user");
}

static string quoted_argument(const string& value)
{
  string result = "'";

  for (char c : value)
    result += c == '\'' ? string("'\\''") : string(1, c);
  return result + '\'';
}

int KeycloakCommand::run()
{
  if (options.count("revoke"))
    return set_enabled(options["revoke"].as<string>(), false) ? 0 : 2;
  if (options.count("restore"))
    return set_enabled(options["restore"].as<string>(), true) ? 0 : 2;
  if (options.count("set-role"))
    return set_role(options["set-role"].as<string>());
  if (options.count("make-admin"))
    return occ(environment, "group:adduser admin " + quoted_argument(options["make-admin"].as<string>())) ? 0 : 2;
  return Super::run();
}

// `occ user:disable` and `user:enable`, which fail for someone who never
// signed in: there is nothing to do then.
bool KeycloakCommand::set_enabled(const string& login, bool enabled)
{
  ostringstream script;

  script
    << "<?php\n"
    << "require getcwd() . '/lib/base.php';\n"
    << "$user = \\OC::$server->get(\\OCP\\IUserManager::class)->get(" << php_string(login) << ");\n"
    << "if (!$user) exit(0);\n"
    << "$user->setEnabled(" << (enabled ? "true" : "false") << ");\n";
  return run_php_script(environment.get_variable("APPLICATION_USER"), environment.get_variable("VAR_DIRECTORY"), script.str());
}

int KeycloakCommand::set_role(const string& login)
{
  const string role = options.count("role") ? options["role"].as<string>() : string();
  ostringstream script;

  if (role != "admin" && role != "user")
  {
    cerr << "--set-role needs --role admin or --role user" << endl;
    return 1;
  }
  script
    << "<?php\n"
    << "require getcwd() . '/lib/base.php';\n"
    << "$user = \\OC::$server->get(\\OCP\\IUserManager::class)->get(" << php_string(login) << ");\n"
    // cms-farm reads this line, and asks again later
    << "if (!$user) { echo \"no account yet\\n\"; exit(0); }\n"
    << "$admins = \\OC::$server->get(\\OCP\\IGroupManager::class)->get('admin');\n"
    << "$admins->" << (role == "admin" ? "addUser" : "removeUser") << "($user);\n";
  return run_php_script(environment.get_variable("APPLICATION_USER"), environment.get_variable("VAR_DIRECTORY"), script.str()) ? 0 : 2;
}

vector<string> KeycloakCommand::redirect_paths() const
{
  return {"/apps/user_oidc/code", "/index.php/apps/user_oidc/code"};
}

bool KeycloakCommand::configure(const Crails::Keycloak::Server& server, const Crails::Keycloak::Application& application)
{
  // installs the app if it isn't there yet (from apps.nextcloud.com)
  if (!occ(environment, "app:enable user_oidc") && !occ(environment, "app:install user_oidc"))
    return false;
  return occ_with_secrets(environment, {
      "user_oidc:provider", provider_name,
      "--clientid", application.client_id,
      "--clientsecret", application.secret,
      "--discoveryuri", server.issuer() + "/.well-known/openid-configuration",
      "--scope", "openid profile email",
      // accounts are identified by the username of keycloak: name@domain
      "--unique-uid", "0",
      "--mapping-uid", "preferred_username",
      "--mapping-email", "preferred_username",
      "--mapping-display-name", "name"
    })
    // the sign-in page leads straight to keycloak (/login?direct=1 for local accounts)
    && occ(environment, "config:app:set user_oidc allow_multiple_user_backends --value=0")
    && secure_admin_account();
}

// The administrator created along with the instance has a known password:
// it gets a random one. `occ user:resetpassword` recovers the account.
bool KeycloakCommand::secure_admin_account()
{
  const string login = HostieVariables::global->variable_or("default-admin-login", "admin");
  const string password = HostieVariables::global->variable_or("default-admin-password", "1234");
  const filesystem::path directory = environment.get_variable("VAR_DIRECTORY");
  ostringstream script;

  script
    << "<?php\n"
    << "require getcwd() . '/lib/base.php';\n"
    << "$users = \\OC::$server->get(\\OCP\\IUserManager::class);\n"
    << "$user = $users->checkPassword(" << php_string(login) << ", " << php_string(password) << ");\n"
    << "if ($user && !$user->setPassword(bin2hex(random_bytes(24)))) exit(1);\n"
    << "if ($user) echo \"The default password of \" . $user->getUID() . \" was replaced by a random one.\\n\";\n";
  return run_php_script(environment.get_variable("APPLICATION_USER"), directory, script.str());
}

bool KeycloakCommand::unconfigure()
{
  return occ(environment, "config:app:delete user_oidc allow_multiple_user_backends")
      && occ(environment, string("user_oidc:provider:delete ") + provider_name + " --force");
}
