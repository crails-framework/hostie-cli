#include "create.hpp"
#include "maintenance.hpp"
#include "../user.hpp"
#include "../databases/mysql.hpp"
#include "../hostie_variables.hpp"
#include "../php.hpp"
#include <crails/cli/process.hpp>
#include <crails/utils/random_string.hpp>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace std;
using namespace Matomo;
namespace fs = std::filesystem;

void CreateCommand::options_description(boost::program_options::options_description& options) const
{
  using namespace std;
  PhpFpmCreator::options_description(options);
  options.add_options()
    ("matomo-source,s", boost::program_options::value<string>(), "source directory for matomo runtime")
    ("email", boost::program_options::value<string>(), "email address of the administrator");
}

// Domain names and addresses end up in configuration files and command lines
static bool is_plain(const string& value)
{
  if (value.empty())
    return false;
  for (const unsigned char c : value)
  {
    if (!isalnum(c) && c != '.' && c != '-' && c != '_' && c != '@' && c != '+')
      return false;
  }
  return true;
}

int CreateCommand::run()
{
  if (InstanceCommand::run() != 0)
    return 13;

  const vector<string> domains = options.count("domains") ? options["domains"].as<vector<string>>() : vector<string>();

  if (domains.empty())
  {
    cerr << "a domain name is required (--domains)" << endl;
    return 1;
  }
  for (const string& domain : domains)
  {
    if (!is_plain(domain))
    {
      cerr << "invalid domain name: " << domain << endl;
      return 1;
    }
  }

  const fs::path source = find_php_source("matomo", "MATOMO_DIRECTORY");
  InstanceUser user;
  MysqlDatabase database;

  if (source.empty() || !fs::exists(source / "console") || !fs::is_directory(source / "vendor"))
  {
    cerr << "no matomo release found in " << source << " (install one with `wizard matomo`)" << endl;
    return 1;
  }
  if (!load_user(user, options))
    return -1;
  database.user = user.name;
  database.database_name = options["name"].as<string>();
  database.database_options = "CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci";
  database.password = Crails::generate_random_string(MysqlDatabase::password_charset, 32);

  if (!create_user(user) ||
      !prepare_runtime_directory(user) ||
      !copy_source(user, source))
    return cancel(user, database);

  environment.set_variables({
    {"APPLICATION_NAME", options["name"].as<string>()},
    {"APPLICATION_USER", user.name},
    {"APPLICATION_TYPE", "Matomo"},
    {"VAR_DIRECTORY",    var_directory.string()},
    {"DATABASE_URL",     database.get_url().to_string()}
  });

  if (!generate_fpm_pool(user) ||
      !prepare_environment_file() ||
      !database.prepare_user() ||
      !database.prepare_database())
    return cancel(user, database);
  state += DatabaseCreated;

  const bool chosen = HostieVariables::global->has_variable("default-admin-password");
  const string password = chosen
    ? default_admin_password()
    : Crails::generate_random_string(MysqlDatabase::password_charset, 20);

  if (!write_configuration(user, database) || !install(password))
    return cancel(user, database);
  if (!install_archive_job(environment, "https://" + domains.front() + '/'))
  {
    cerr << "could not install the report archiving job" << endl;
    return 14;
  }
  cout << "Matomo is installed. Administrator account: " << default_admin_login() << endl;
  if (!chosen)
    cout << "Its password, shown this once: " << password << endl;
  return 0;
}

// The whole release is copied: there is one instance, not many sharing code
bool CreateCommand::copy_source(const InstanceUser& user, const fs::path& source)
{
  error_code error;

  fs::copy(source, var_directory, fs::copy_options::recursive | fs::copy_options::copy_symlinks | fs::copy_options::overwrite_existing, error);
  if (error)
  {
    cerr << "could not copy " << source << ": " << error.message() << endl;
    return false;
  }
  // the web server reads through the instance's group, nobody else gets in
  return Crails::run_command({"chown", {"-R", "-h", user.name + ':' + user.group, var_directory.string()}})
    && Crails::run_command({"chmod", {"-R", "u=rwX,g=rX,o=", var_directory.string()}});
}

bool CreateCommand::write_configuration(const InstanceUser& user, const MysqlDatabase& database)
{
  const fs::path path = var_directory / "config" / "config.ini.php";
  string version;
  error_code error;

  Crails::run_command("mysql --version", version);
  {
    ofstream stream(path, ios::trunc);

    // the file holds the database password: the web server doesn't get to it
    fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write, error);
    stream
      << "; <?php exit; ?> DO NOT REMOVE THIS LINE\n"
      << "[database]\n"
      << "host = \"" << database.hostname << "\"\n"
      << "port = " << database.port << '\n'
      << "username = \"" << database.user << "\"\n"
      << "password = \"" << database.password << "\"\n"
      << "dbname = \"" << database.database_name << "\"\n"
      << "tables_prefix = \"matomo_\"\n"
      << "schema = \"" << (version.find("MariaDB") != string::npos ? "Mariadb" : "Mysql") << "\"\n"
      << "charset = \"utf8mb4\"\n"
      << "collation = \"utf8mb4_general_ci\"\n\n"
      << "[General]\n"
      << "salt = \"" << Crails::generate_random_string("0123456789abcdef", 32) << "\"\n"
      << "installation_in_progress = 1\n"
      << "assume_secure_protocol = 1\n"
      << "force_ssl = 1\n"
      << "enable_auto_update = 0\n"
      << "enable_browser_archiving_triggering = 0\n"
      << "browser_archiving_disabled_enforce = 1\n";
    for (const string& domain : options["domains"].as<vector<string>>())
      stream << "trusted_hosts[] = \"" << domain << "\"\n";
    if (!stream.good())
    {
      cerr << "could not write " << path << endl;
      return false;
    }
  }
  return Crails::run_command({"chown", {user.name + ':' + user.group, path.string()}});
}

// Matomo only has a web installer: these are its steps
bool CreateCommand::install(const string& password)
{
  const string login = default_admin_login();
  string email = options.count("email") ? options["email"].as<string>() : string();
  const string domain = options["domains"].as<vector<string>>().front();
  ostringstream finish;

  if (email.empty())
    email = getenv("WEBMASTER_EMAIL") ? string(getenv("WEBMASTER_EMAIL")) : "admin@" + domain;
  if (!run_in_matomo(environment,
        "if (!\\Piwik\\DbHelper::getTablesInstalled()) {\n"
        "  \\Piwik\\DbHelper::createTables();\n"
        "  \\Piwik\\DbHelper::createAnonymousUser();\n"
        "  \\Piwik\\DbHelper::recordInstallVersion();\n"
        "  \\Piwik\\Plugin\\Manager::getInstance()->installLoadedPlugins();\n"
        "}\n")
      || !console(environment, "core:update --yes > /dev/null"))
    return false;
  finish
    << "$users = \\Piwik\\Plugins\\UsersManager\\API::getInstance();\n"
    << "$users->addUser(" << php_string(login) << ", " << php_string(password) << ", " << php_string(email) << ");\n"
    << "(new \\Piwik\\Plugins\\UsersManager\\Model())->setSuperUserAccess(" << php_string(login) << ", true);\n"
    // Matomo wants a first website: this one measures nothing until it is used
    << "\\Piwik\\Plugins\\SitesManager\\API::getInstance()->addSite('Matomo', " << php_string("https://" + domain) << ");\n"
    << "$config = \\Piwik\\Config::getInstance();\n"
    << "unset($config->General['installation_in_progress'], $config->General['installation_first_accessed']);\n"
    << "$config->forceSave();\n";
  return run_in_matomo(environment, finish.str());
}

void CreateCommand::append_custom_fpm_pool_settings(ostream& stream)
{
  stream
    << "php_value[memory_limit] = 512M\n";
}

int CreateCommand::cancel(InstanceUser& user, MysqlDatabase& database)
{
  remove_jobs(environment.get_project_name());
  if ((state & DatabaseCreated) > 0)
    database.drop_database();
  return PhpFpmCreator::cancel(user);
}
