#include "keycloak_command.hpp"
#include "../hostie_variables.hpp"
#include <crails/cli/process.hpp>
#include <crails/cli/with_path.hpp>
#include <filesystem>
#include <iostream>
#include <sstream>

using namespace std;
using namespace Odoo;

// OCA's OpenID Connect module: Odoo's own OAuth sign-in cannot tell whether a
// token from keycloak was issued for this instance.
static const char* module_url =
  "https://files.pythonhosted.org/packages/e3/3e/9d5518c84d8ab13c7a451c6981c86a768d4ffb5d55f87f3124647de3d5e7/"
  "odoo_addon_auth_oidc-19.0.1.0.0.3-py3-none-any.whl";
static const char* module_checksum = "d2d1c2123348c210f5005056109e82355401e65d77f0f765d2677651227066ae";
static const char* odoo_series = "19.0";

static string python_string(const string& value)
{
  string result = "'";

  for (char c : value)
  {
    if (c == '\n')
      result += "\\n";
    else if (c == '\r')
      result += "\\r";
    else
      result += (c == '\'' || c == '\\') ? string{'\\', c} : string(1, c);
  }
  return result + '\'';
}

void KeycloakCommand::options_description(boost::program_options::options_description& options) const
{
  using boost::program_options::value;

  Super::options_description(options);
  options.add_options()
    ("grant", value<string>(), "give a keycloak user an account, or enable it again")
    ("make-admin", value<string>(), "same as --grant, as an administrator")
    ("revoke", value<string>(), "disable an account, ending its sessions")
    ("set-role", value<string>(), "like --grant, with the --role")
    ("role", value<string>(), "admin or user");
}

int KeycloakCommand::run()
{
  try
  {
    if (options.count("grant"))
      return grant(options["grant"].as<string>());
    if (options.count("make-admin"))
      return grant(options["make-admin"].as<string>(), "admin");
    if (options.count("set-role"))
    {
      const string role = options.count("role") ? options["role"].as<string>() : string();

      if (role != "admin" && role != "user")
      {
        cerr << "--set-role needs --role admin or --role user" << endl;
        return 1;
      }
      return grant(options["set-role"].as<string>(), role);
    }
    if (options.count("revoke"))
      return revoke(options["revoke"].as<string>()) ? 0 : 2;
  }
  catch (const exception& error)
  {
    cerr << error.what() << endl;
    return 2;
  }
  return Super::run();
}

bool KeycloakCommand::run_odoo(vector<string> arguments, const string& input) const
{
  const filesystem::path var_directory = environment.get_variable("VAR_DIRECTORY");
  const filesystem::path bin = find_odoo_bin();
  Crails::WithPath path_lock(var_directory);
  Crails::ExecutableCommand command;

  if (bin.empty())
  {
    cerr << "Could not locate odoo binary" << endl;
    return false;
  }
  command.path = "sudo";
  command << "-u" << environment.get_variable("APPLICATION_USER")
          << "env" << ("ODOO_RC=" + environment.get_variable("ODOO_RC"))
          << bin.string();
  for (const string& argument : arguments)
    command << argument;
  // log to the terminal rather than to the instance's log file
  command << "-d" << environment.get_variable("APPLICATION_NAME") << "--logfile=" << "--log-level=warn";
  if (!input.empty())
    command.input = input;
  return Crails::run_command(command);
}

// `env` is Odoo's environment, as the superuser
bool KeycloakCommand::run_script(const string& script) const
{
  // the running server only drops its caches (sessions among them) when signaled
  return run_odoo({"shell", "--no-http"}, script + "env.cr.commit()\nenv.registry.signal_changes()\n");
}

// The data directory of an instance is part of its addons path
bool KeycloakCommand::install_module()
{
  const filesystem::path addons = filesystem::path(environment.get_variable("VAR_DIRECTORY")) / "addons" / odoo_series;
  const filesystem::path module = addons / "auth_oidc";

  if (!filesystem::exists(module / "__manifest__.py"))
  {
    char directory_template[] = "/tmp/hostie-odoo-XXXXXX";

    if (!mkdtemp(directory_template))
      return false;
    const filesystem::path directory(directory_template);
    const filesystem::path wheel = directory / "auth_oidc.whl";
    Crails::ExecutableCommand download, verify, extract;
    bool success;

    download.path = "curl";
    download << "-sSfL" << "-o" << wheel.string() << module_url;
    verify.path = "sha256sum";
    verify << "--check" << "--quiet";
    verify.input = string(module_checksum) + "  " + wheel.string() + "\n";
    extract.path = "python3";
    extract << "-I" << "-m" << "zipfile" << "-e" << wheel.string() << (directory / "content").string();
    success = Crails::run_command(download)
           && Crails::run_command(verify)
           && Crails::run_command(extract);
    if (success)
    {
      filesystem::create_directories(addons);
      filesystem::copy(directory / "content" / "odoo" / "addons" / "auth_oidc", module, filesystem::copy_options::recursive);
      // Odoo creates its own directories next to the module
      success = Crails::run_command({"chown", {
        environment.get_variable("APPLICATION_USER"),
        addons.parent_path().string(),
        addons.string()
      }});
    }
    filesystem::remove_all(directory);
    if (!success)
      return false;
  }
  return run_odoo({"-i", "auth_oidc", "--stop-after-init", "--no-http"});
}

vector<string> KeycloakCommand::redirect_paths() const
{
  return {"/auth_oauth/signin"};
}

bool KeycloakCommand::configure(const Crails::Keycloak::Server& server, const Crails::Keycloak::Application& application)
{
  const string endpoint = server.issuer() + "/protocol/openid-connect/";
  const string default_password = HostieVariables::global->variable_or("default-admin-password", "1234");
  ostringstream script;

  if (!install_module())
    return false;
  script
    << "import secrets\n"
    // odoo doesn't fail when it can't install a module
    << "assert env['ir.module.module'].search([('name', '=', 'auth_oidc'), ('state', '=', 'installed')]), "
    << "'auth_oidc is not installed: is python3-jose missing?'\n"
    << "values = {\n"
    << "  'name': 'keycloak', 'body': 'Sign in', 'enabled': True, 'flow': 'id_token_code',\n"
    << "  'scope': 'openid profile email',\n"
    << "  'client_id': " << python_string(application.client_id) << ",\n"
    << "  'client_secret': " << python_string(application.secret) << ",\n"
    << "  'auth_endpoint': " << python_string(endpoint + "auth") << ",\n"
    << "  'token_endpoint': " << python_string(endpoint + "token") << ",\n"
    << "  'jwks_uri': " << python_string(endpoint + "certs") << "}\n"
    << "providers = env['auth.oauth.provider']\n"
    << "provider = providers.search([('name', '=', 'keycloak')], limit=1)\n"
    << "provider.write(values) if provider else providers.create(values)\n"
    << "env.ref('auth_oauth.provider_openerp').enabled = False\n"
    // accounts are only created by `--grant`, and have no password
    << "settings = env['ir.config_parameter']\n"
    << "settings.set_param('auth_signup.invitation_scope', 'b2b')\n"
    << "settings.set_param('auth_signup.reset_password', 'False')\n"
    // the administrator created along with the instance has a known password
    << "admin = env.ref('base.user_admin')\n"
    << "env.cr.execute('SELECT password FROM res_users WHERE id = %s', [admin.id])\n"
    << "stored = env.cr.fetchone()[0]\n"
    << "if stored and admin._crypt_context().verify(" << python_string(default_password) << ", stored):\n"
    << "  admin.password = secrets.token_urlsafe(32)\n"
    << "  print('The default password of ' + admin.login + ' was replaced by a random one.')\n";
  return run_script(script.str()) && restart_service();
}

bool KeycloakCommand::unconfigure()
{
  return run_script("env['auth.oauth.provider'].search([('name', '=', 'keycloak')]).enabled = False\n");
}

static const char* find_provider =
  "provider = env['auth.oauth.provider'].search([('name', '=', 'keycloak'), ('enabled', '=', True)], limit=1)\n"
  "assert provider, 'sign-in through keycloak is not set up for this instance'\n"
  "users = env['res.users'].with_context(active_test=False, no_reset_password=True)\n";

int KeycloakCommand::grant(const string& login, const string& role)
{
  const string client_id = environment.get_variable("KEYCLOAK_CLIENT_ID");
  Crails::Keycloak::Admin keycloak = ::Keycloak::connect();
  string user_id;

  if (client_id.empty())
  {
    cerr << "run this command without --grant first, to set up sign-in" << endl;
    return 1;
  }
  const auto user = keycloak.find_user(login, user_id);

  if (!user)
  {
    cerr << "no such user in keycloak: " << login << endl;
    return 1;
  }
  const string full_name = user->first_name.empty() || user->last_name.empty()
    ? user->first_name + user->last_name
    : user->first_name + ' ' + user->last_name;
  ostringstream script;

  script
    << find_provider
    << "uid = " << python_string(user_id) << "\n"
    << "login = " << python_string(user->username) << "\n"
    << "user = users.search([('oauth_provider_id', '=', provider.id), ('oauth_uid', '=', uid)])\n"
    // an account with the same login is taken over
    << "user = user or users.search([('login', '=', login)])\n"
    << "values = {'active': True, 'login': login, 'oauth_provider_id': provider.id, 'oauth_uid': uid}\n"
    << "if user:\n"
    << "  user.write(values)\n"
    << "else:\n"
    << "  user = users.create(dict(values, name=" << python_string(full_name.empty() ? login : full_name)
    << ", email=" << python_string(user->email.empty() ? login : user->email) << "))\n";
  // 4 adds the group, 3 removes it
  if (!role.empty())
    script << "user.write({'group_ids': [(" << (role == "admin" ? '4' : '3') << ", env.ref('base.group_system').id)]})\n";
  if (!run_script(script.str()))
    return 2;
  keycloak.grant_access(user_id, client_id);
  return 0;
}

bool KeycloakCommand::revoke(const string& login)
{
  const string client_id = environment.get_variable("KEYCLOAK_CLIENT_ID");
  ostringstream script;

  script
    << find_provider
    << "user = users.search([('login', '=', " << python_string(login) << ")])\n"
    << "user.write({'active': False, 'oauth_access_token': False})\n";
  if (!run_script(script.str()))
    return false;
  if (!client_id.empty())
  {
    Crails::Keycloak::Admin keycloak = ::Keycloak::connect();
    const auto user_id = keycloak.find_user_id(login);

    if (user_id)
      keycloak.revoke_access(*user_id, client_id);
  }
  return true;
}
