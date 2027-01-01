#include "setup.hpp"
#include "../../databases/mysql.hpp"
#include "../../environment.hpp"
#include "../../hostie_variables.hpp"
#include "../../nginx/site.hpp"
#include "../../user.hpp"
#include <crails/keycloak/admin.hpp>
#include <crails/cli/process.hpp>
#include <crails/utils/random_string.hpp>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>

using namespace std;
using namespace KeycloakWizard;
namespace fs = std::filesystem;

static const char* account_name = "keycloak";

static string setting(const char* variable, const char* name, const string& fallback = "")
{
  const char* value = getenv(variable);

  return value ? string(value) : HostieVariables::global->variable_or(name, fallback);
}

bool Setup::load()
{
  hostname    = setting("KEYCLOAK_HOSTNAME", "keycloak-hostname");
  realm       = setting("KEYCLOAK_REALM", "keycloak-realm", "cloud");
  mail_server = setting("KEYCLOAK_SMTP", "keycloak-smtp");
  mail_from   = setting("KEYCLOAK_MAIL_FROM", "keycloak-mail-from", "no-reply@" + hostname);
  port        = static_cast<unsigned short>(atoi(setting("KEYCLOAK_HTTP_PORT", "keycloak-http-port", "8180").c_str()));
  if (hostname.empty() || hostname.find_first_of("/: \n") != string::npos)
  {
    cerr << "set KEYCLOAK_HOSTNAME to the domain name users will reach keycloak at" << endl;
    return false;
  }
  return port != 0;
}

bool Setup::prepare_user() const
{
  InstanceUser user;

  user.name = user.group = account_name;
  return user.require();
}

bool Setup::configure()
{
  MysqlDatabase database;
  string version;
  const fs::path configuration = home / "conf" / "keycloak.conf";
  error_code error;

  database.user = database.database_name = account_name;
  database.database_options = "CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci";
  database.password = Crails::generate_random_string(MysqlDatabase::password_charset, 32);
  if (!database.prepare_user())
    return false;
  // an existing database is kept
  if (!database.run_query("DO 1", database.database_name))
  {
    if (!database.prepare_database())
      return false;
  }
  else if (!database.run_query("GRANT ALL PRIVILEGES ON keycloak.* TO 'keycloak'@'localhost'"))
    return false;

  database_url = database.get_url().to_string();
  Crails::run_command("mysql --version", version);
  fs::create_directories(configuration.parent_path(), error);
  {
    ofstream stream(configuration, ios::trunc);

    // the file holds a password
    fs::permissions(configuration, fs::perms::owner_read | fs::perms::owner_write, error);
    stream
      << "# managed by hostie-cli\n"
      << "db=" << (version.find("MariaDB") != string::npos ? "mariadb" : "mysql") << '\n'
      << "db-url-host=127.0.0.1\n"
      << "db-url-database=" << database.database_name << '\n'
      << "db-username=" << database.user << '\n'
      << "db-password=" << database.password << '\n'
      // only nginx talks to it
      << "http-enabled=true\n"
      << "http-host=127.0.0.1\n"
      << "http-port=" << port << '\n'
      << "hostname=https://" << hostname << '\n'
      << "proxy-headers=xforwarded\n";
    if (!stream.good())
    {
      cerr << "could not write " << configuration << endl;
      return false;
    }
  }
  return Crails::run_command("chown keycloak:keycloak " + configuration.string());
}

bool Setup::create_bootstrap_account()
{
  bootstrap_client = "hostie-setup-" + Crails::generate_random_string("abcdefghijklmnopqrstuvwxyz", 6);
  bootstrap_secret = Crails::generate_random_string(MysqlDatabase::password_charset, 32);
  // through the environment: it must not appear in the process list
  setenv("HOSTIE_KEYCLOAK_SECRET", bootstrap_secret.c_str(), 1);
  const bool created = Crails::run_command(
    "sudo --preserve-env=HOSTIE_KEYCLOAK_SECRET,JAVA_HOME -u " + string(account_name) + ' '
    + (home / "bin" / "kc.sh").string() + " bootstrap-admin service --no-prompt"
    + " --client-id=" + bootstrap_client + " --client-secret:env=HOSTIE_KEYCLOAK_SECRET"
  );
  unsetenv("HOSTIE_KEYCLOAK_SECRET");
  return created;
}

static void save_url(const fs::path& path, const string& url)
{
  ofstream stream(path, ios::trunc);
  error_code error;

  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write, error);
  stream << url << '\n';
  if (!stream.good())
    cerr << "could not write " << path << endl;
}

// An instance like the others, so that `nginx configure` and `certify` apply
static bool configure_site(const KeycloakWizard::Setup& setup)
{
  const string& hostname = setup.hostname;
  const unsigned short port = setup.port;
  // everything is proxied: nothing gets served from this directory
  const fs::path root = InstanceEnvironment::get_root_path() / "keycloak-www";
  error_code error;
  InstanceEnvironment environment;
  Nginx::ConfigureSite command;
  const char* arguments[] = {"configure", "--name", account_name};

  fs::create_directories(root, error);
  environment.set_project_name(account_name);
  environment.set_variables({
    {"APPLICATION_NAME", account_name},
    {"APPLICATION_TYPE", "Keycloak"},
    {"APPLICATION_PORT", to_string(port)},
    {"APPLICATION_USER", account_name},
    {"VAR_DIRECTORY",    root.string()},
    {"HOSTIE_DOMAINS",   hostname},
    {"DATABASE_URL",     setup.database_url},
    {"KEYCLOAK_HOME",    setup.home.string()}
  });
  return environment.save()
    && command.initialize(3, arguments)
    && command.run() == 0;
}

bool Setup::configure_realm() const
{
  Crails::Keycloak::Server server{"http://127.0.0.1:" + to_string(port), realm, bootstrap_client, bootstrap_secret};
  string client_secret = Crails::generate_random_string("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", 40);

  // running the wizard again (to upgrade, or change a setting) keeps the
  // secret that the CMS Farm was configured with
  if (HostieVariables::global->has_variable("keycloak-url"))
  {
    try
    {
      client_secret = Crails::Keycloak::Server::from_url(HostieVariables::global->variable("keycloak-url")).client_secret;
    }
    catch (const exception& error)
    {
      cerr << "replacing the invalid keycloak-url: " << error.what() << endl;
    }
  }

  cerr << "waiting for keycloak to start..." << endl;
  for (int attempt = 0 ; ; ++attempt)
  {
    try
    {
      Crails::Keycloak::Admin admin(server, "master");

      admin.ensure_realm();
      break ;
    }
    catch (const Crails::Keycloak::Error& error)
    {
      // not listening yet, or still starting
      if (attempt >= 90 || (error.get_status() != 0 && error.get_status() < 500))
      {
        cerr << error.what() << endl;
        return false;
      }
      this_thread::sleep_for(chrono::seconds(2));
    }
  }
  try
  {
    Crails::Keycloak::Admin admin(server, "master");

    if (!mail_server.empty())
      admin.set_mail_server(mail_server, mail_from);
    admin.ensure_service_account("hostie", client_secret);
    HostieVariables::global->variable("keycloak-url",
      Crails::Keycloak::Server{"https://" + hostname, realm, "hostie", client_secret}.to_url());
    HostieVariables::global->save();
    // backed up with the database, which holds the same secret
    save_url(home / "conf" / "hostie-keycloak-url", HostieVariables::global->variable("keycloak-url"));
    // the temporary administrator has served its purpose
    Crails::Keycloak::Server master = server;
    master.realm = "master";
    Crails::Keycloak::Admin(master).remove_application(bootstrap_client);
  }
  catch (const exception& error)
  {
    cerr << error.what() << endl;
    return false;
  }
  if (!configure_site(*this))
  {
    cerr << "the nginx site could not be configured (retry with `nginx configure -n keycloak`)" << endl;
    return false;
  }
  cout
    << "\nKeycloak is installed. What is left to do:\n"
    << "  1. point " << hostname << " to this server, then run `hostie-cli nginx certify -n keycloak`\n"
    << "     (the `keycloak` commands only work once the certificate is there)\n"
    << "  2. to administrate it yourself, stop the service and run\n"
    << "     sudo -u keycloak " << (home / "bin" / "kc.sh").string() << " bootstrap-admin user\n"
    << (mail_server.empty() ? "  3. set the mail server of the realm, or invitations can't be sent\n" : "")
    << "The CMS Farm needs the `keycloak-url` value of the hostie rc file.\n";
  return true;
}
