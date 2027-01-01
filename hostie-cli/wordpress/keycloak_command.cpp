#include "keycloak_command.hpp"
#include "plugin_package.hpp"
#include "wordpress_org.hpp"
#include "../isolation.hpp"
#include "../php.hpp"
#include "../hostie_variables.hpp"
#include <filesystem>
#include <iostream>
#include <sstream>

using namespace std;
using namespace Wordpress;

static const char* plugin_slug = "daggerhart-openid-connect-generic";

// The plugin won't link an existing account to someone whose `email` claim is
// unverified. That claim doesn't matter here: accounts are matched on the
// username of keycloak, which only administrators set.
static const char* linking_filter =
  "<?php\n"
  "/*\n"
  " * Plugin Name: Keycloak account linking (hostie)\n"
  " * Description: Written by `hostie-cli wordpress keycloak`: links existing accounts by Keycloak username.\n"
  " */\n"
  "add_filter('openid-connect-generic-alter-user-claim', function ($claim) {\n"
  "  unset($claim['email_verified']);\n"
  "  return $claim;\n"
  "});\n";
// a regular plugin: mu-plugins is shared by every instance
static const char* linking_filter_plugin = "hostie-keycloak.php";

void KeycloakCommand::options_description(boost::program_options::options_description& options) const
{
  using boost::program_options::value;

  Super::options_description(options);
  options.add_options()
    ("default-role", value<string>()->default_value("editor"), "role of new accounts")
    ("auto-login", "send visitors of the login page straight to keycloak")
    ("title", value<string>(), "site title, when the site still has to be installed")
    ("admin-email", value<string>(), "administrator address, when the site still has to be installed")
    ("plugin-url", value<string>(), "where to download the OpenID Connect plugin from (defaults to wordpress.org)")
    ("make-admin", value<string>(), "make a user administrator (after their first sign-in)")
    ("revoke", value<string>(), "end the sessions and application passwords of a user")
    ("set-role", value<string>(), "give a user the --role, creating their account if needed")
    ("role", value<string>(), "administrator, editor, author, contributor or subscriber");
}

bool KeycloakCommand::run_script(const string& script) const
{
  return run_php_script(
    environment.get_variable("APPLICATION_USER"),
    environment.get_variable("VAR_DIRECTORY"),
    script
  );
}

static string script_header(const string& domain)
{
  return "<?php\n"
         "$_SERVER['HTTP_HOST'] = " + php_string(domain) + ";\n"
         "$_SERVER['REQUEST_URI'] = '/';\n"
         "$_SERVER['HTTPS'] = 'on';\n";
}

static const char* find_user =
  "require getcwd() . '/wp-load.php';\n"
  "$user = get_user_by('login', $name) ?: get_user_by('email', $name);\n"
  "if (!$user) { fwrite(STDERR, \"no such user: $name\\n\"); exit(1); }\n";

int KeycloakCommand::run()
{
  const vector<string> names = domains();
  const string domain = names.empty() ? "localhost" : names.front();

  if (options.count("make-admin"))
    return run_script(script_header(domain)
      + "$name = " + php_string(options["make-admin"].as<string>()) + ";\n" + find_user
      + "$user->set_role('administrator');\n") ? 0 : 2;
  if (options.count("set-role"))
  {
    const string role = options.count("role") ? options["role"].as<string>() : string();

    if (role.empty())
    {
      cerr << "--set-role needs a --role" << endl;
      return 1;
    }
    return run_script(script_header(domain)
      + "$name = " + php_string(options["set-role"].as<string>()) + ";\n"
      + "$role = " + php_string(role) + ";\n"
      + "require getcwd() . '/wp-load.php';\n"
      + "if (!get_role($role)) { fwrite(STDERR, \"no such role: $role\\n\"); exit(1); }\n"
      + "$user = get_user_by('login', $name) ?: get_user_by('email', $name);\n"
      + "if ($user) { $user->set_role($role); exit(0); }\n"
      // linked to their keycloak account at their first sign-in
      + "$id = wp_insert_user(array('user_login' => $name, 'user_email' => $name, 'role' => $role,\n"
      + "  'user_pass' => bin2hex(random_bytes(24))));\n"
      + "if (is_wp_error($id)) { fwrite(STDERR, $id->get_error_message() . \"\\n\"); exit(1); }\n") ? 0 : 2;
  }
  if (options.count("revoke"))
    return run_script(script_header(domain)
      + "$name = " + php_string(options["revoke"].as<string>()) + ";\n"
      // someone who never signed in has nothing to end
      + "require getcwd() . '/wp-load.php';\n"
      + "$user = get_user_by('login', $name) ?: get_user_by('email', $name);\n"
      + "if (!$user) exit(0);\n"
      // the next sign-in links again: an account deleted then created anew in
      // keycloak gets a new identifier
      + "delete_user_option($user->ID, 'openid-connect-generic-subject-identity', true);\n"
      + "WP_Session_Tokens::get_instance($user->ID)->destroy_all();\n"
      + "if (class_exists('WP_Application_Passwords')) WP_Application_Passwords::delete_all_application_passwords($user->ID);\n") ? 0 : 2;
  return Super::run();
}

vector<string> KeycloakCommand::redirect_paths() const
{
  return {"/wp-admin/admin-ajax.php?action=openid-connect-authorize"};
}

bool KeycloakCommand::install_plugin()
{
  const filesystem::path target = filesystem::path(environment.get_variable("VAR_DIRECTORY")) / "wp-content" / "plugins" / plugin_slug;
  const string user = environment.get_variable("APPLICATION_USER");
  const bool custom = options.count("plugin-url") > 0;

  if (filesystem::exists(target))
    return true;
  const PackageResult result = download_and_install_plugin(
    custom ? options["plugin-url"].as<string>() : Org::plugin_download_url(plugin_slug, string()),
    custom, target, user, Isolation::primary_group(user)
  );
  if (result.status != PackageResult::Installed)
    cerr << "could not install the " << plugin_slug << " plugin: " << result.message << endl;
  return result.status == PackageResult::Installed;
}

// Instances are created without going through WordPress's installer: done here,
// so that the site is never left open for the first visitor to claim.
bool KeycloakCommand::install_site(const string& domain)
{
  const string login = HostieVariables::global->variable_or("default-admin-login", "admin");
  const string title = options.count("title") ? options["title"].as<string>() : environment.get_project_name();
  const string email = options.count("admin-email") ? options["admin-email"].as<string>() : login + '@' + domain;
  ostringstream script;

  script
    << script_header(domain)
    << "define('WP_INSTALLING', true);\n"
    << "require getcwd() . '/wp-load.php';\n"
    << "require_once ABSPATH . 'wp-admin/includes/upgrade.php';\n"
    << "if (is_blog_installed()) exit(0);\n"
    << "define('WP_SITEURL', " << php_string("https://" + domain) << ");\n"
    // the password is not kept: administrators sign in through keycloak
    << "wp_install(" << php_string(title) << ", " << php_string(login) << ", " << php_string(email)
    << ", true, '', bin2hex(random_bytes(24)));\n"
    << "update_option('siteurl', WP_SITEURL);\n"
    << "update_option('home', WP_SITEURL);\n"
    << "echo \"WordPress installed.\\n\";\n";
  return run_script(script.str());
}

bool KeycloakCommand::configure(const Crails::Keycloak::Server& server, const Crails::Keycloak::Application& application)
{
  const string domain = domains().front();
  const string protocol = server.issuer() + "/protocol/openid-connect/";
  ostringstream script;

  if (!install_site(domain) || !install_plugin())
    return false;
  script
    << script_header(domain)
    << "require getcwd() . '/wp-load.php';\n"
    << "require_once ABSPATH . 'wp-admin/includes/plugin.php';\n"
    << "$result = activate_plugin(" << php_string(string(plugin_slug) + "/openid-connect-generic.php") << ");\n"
    << "if (is_wp_error($result)) { fwrite(STDERR, $result->get_error_message() . \"\\n\"); exit(1); }\n"
    << "update_option('default_role', " << php_string(options["default-role"].as<string>()) << ");\n"
    << "$settings = (array) get_option('openid_connect_generic_settings', array());\n"
    << "update_option('openid_connect_generic_settings', array_merge($settings, array(\n"
    << "  'login_type' => " << php_string(options.count("auto-login") ? "auto" : "button") << ",\n"
    << "  'client_id' => " << php_string(application.client_id) << ",\n"
    << "  'client_secret' => " << php_string(application.secret) << ",\n"
    << "  'scope' => 'openid profile email',\n"
    << "  'issuer' => " << php_string(server.issuer()) << ",\n"
    << "  'endpoint_login' => " << php_string(protocol + "auth") << ",\n"
    << "  'endpoint_token' => " << php_string(protocol + "token") << ",\n"
    << "  'endpoint_userinfo' => " << php_string(protocol + "userinfo") << ",\n"
    << "  'endpoint_jwks' => " << php_string(protocol + "certs") << ",\n"
    << "  'endpoint_end_session' => " << php_string(protocol + "logout") << ",\n"
    // accounts are identified by the username of keycloak: name@domain
    << "  'identity_key' => 'preferred_username',\n"
    << "  'nickname_key' => 'preferred_username',\n"
    << "  'email_format' => '{preferred_username}',\n"
    << "  'displayname_format' => '{name}',\n"
    << "  'create_if_does_not_exist' => 1,\n"
    // that address is set by administrators, not by the user: it is safe to link on
    << "  'link_existing_users' => 1,\n"
    << "  'link_unverified_users' => 1,\n"
    // accounts that signed in through keycloak can't use or reset a password here
    << "  'password_login' => 'linked',\n";
  if (server.base_url.find("://127.0.0.1") != string::npos || server.base_url.find("://localhost") != string::npos)
    script << "  'allow_internal_idp' => 1,\n";
  script
    << ")));\n"
    << "if (file_put_contents(WP_PLUGIN_DIR . '/' . " << php_string(linking_filter_plugin) << ", " << php_string(linking_filter) << ") === false) exit(1);\n"
    // the list of plugins was read before this file existed
    << "wp_clean_plugins_cache(false);\n"
    << "$result = activate_plugin(" << php_string(linking_filter_plugin) << ");\n"
    << "if (is_wp_error($result)) { fwrite(STDERR, $result->get_error_message() . \"\\n\"); exit(1); }\n";
  return run_script(script.str());
}

bool KeycloakCommand::unconfigure()
{
  return run_script(script_header(domains().empty() ? "localhost" : domains().front())
    + "require getcwd() . '/wp-load.php';\n"
    + "require_once ABSPATH . 'wp-admin/includes/plugin.php';\n"
    + "deactivate_plugins(array(" + php_string(string(plugin_slug) + "/openid-connect-generic.php") + ", "
    + php_string(linking_filter_plugin) + "));\n"
    + "@unlink(WP_PLUGIN_DIR . '/' . " + php_string(linking_filter_plugin) + ");\n");
}
