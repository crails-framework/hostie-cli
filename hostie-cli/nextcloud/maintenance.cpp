#include "maintenance.hpp"
#include "../cron.hpp"
#include "../environment.hpp"
#include "../databases/mysql.hpp"
#include "../php.hpp"
#include <crails/cli/filesystem.hpp>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unistd.h>

using namespace std;
using Cron::shell_quoted;
namespace fs = std::filesystem;

bool NextCloud::occ(const InstanceEnvironment& environment, const string& arguments)
{
  const string command =
    "cd " + shell_quoted(environment.get_variable("VAR_DIRECTORY")) +
    " && sudo -u " + shell_quoted(environment.get_variable("APPLICATION_USER")) +
    " php occ " + arguments;

  cout << "+ " << command << endl;
  return system(command.c_str()) == 0;
}

bool NextCloud::set_maintenance_mode(const InstanceEnvironment& environment, bool enabled)
{
  return occ(environment, enabled ? "maintenance:mode --on" : "maintenance:mode --off");
}

fs::path NextCloud::background_job_path(const string& instance)
{
  return Cron::job_path("nextcloud", instance);
}

fs::path NextCloud::backup_job_path(const string& instance)
{
  return Cron::backup_job_path(instance);
}

bool NextCloud::install_background_job(const InstanceEnvironment& environment)
{
  const string directory = environment.get_variable("VAR_DIRECTORY");
  const string user = environment.get_variable("APPLICATION_USER");
  const bool written = Cron::write_job(
    background_job_path(environment.get_project_name()),
    "*/5 * * * * " + user + " php -f " + shell_quoted(directory + "/cron.php")
  );

  // tells NextCloud that cron runs its tasks, rather than page visits
  return written && occ(environment, "background:cron");
}

bool NextCloud::is_cron_schedule(const string& schedule)
{
  return Cron::is_schedule(schedule);
}

bool NextCloud::install_backup_job(const InstanceEnvironment& environment, const string& schedule)
{
  return Cron::install_backup_job(environment, "nextcloud", schedule);
}

void NextCloud::remove_jobs(const string& instance)
{
  error_code error;

  fs::remove(background_job_path(instance), error);
  fs::remove(backup_job_path(instance), error);
}

bool NextCloud::adopt_restored_files(const InstanceEnvironment& environment)
{
  const string directory = environment.get_variable("VAR_DIRECTORY");
  const string user = environment.get_variable("APPLICATION_USER");
  // the backup holds the ids of the instance it was taken from; -h: links
  // themselves, never what they point to
  const string command = "chown -R -h " + shell_quoted(user + ':' + user) + ' ' + shell_quoted(directory);

  cout << "+ " << command << endl;
  if (system(command.c_str()) != 0)
    return false;
  // links to the shared source belong to root, like their targets
  for (const char* name : {"core", "dist", "3rdparty"})
  {
    const fs::path link = fs::path(directory) / name;

    if (fs::is_symlink(link) && lchown(link.c_str(), 0, 0) != 0)
      return false;
  }
  return true;
}

bool NextCloud::point_config_to(const InstanceEnvironment& environment, const MysqlDatabase& database)
{
  const fs::path directory = environment.get_variable("VAR_DIRECTORY");
  const string config = (directory / "config" / "config.php").string();
  ostringstream script;

  script
    << "<?php\n"
    << "$f = " << php_string(config) << ";\n"
    << "include $f;\n"
    << "if (!isset($CONFIG)) exit(1);\n"
    << "$CONFIG['dbname'] = " << php_string(database.database_name) << ";\n"
    << "$CONFIG['dbuser'] = " << php_string(database.user) << ";\n"
    << "$CONFIG['dbpassword'] = " << php_string(database.password) << ";\n"
    << "if (isset($CONFIG['datadirectory']) && basename($CONFIG['datadirectory']) === 'data')\n"
    << "  $CONFIG['datadirectory'] = " << php_string((directory / "data").string()) << ";\n"
    << "exit(file_put_contents($f, \"<?php\\n\\$CONFIG = \" . var_export($CONFIG, true) . \";\\n\") ? 0 : 1);\n";
  return run_php_script(environment.get_variable("APPLICATION_USER"), directory, script.str());
}

// Same as `php occ <arguments>`, for arguments that hold secrets: they are set up inside PHP instead of being on a command line.
bool NextCloud::occ_with_secrets(const InstanceEnvironment& environment, const vector<string>& arguments, const map<string, string>& variables)
{
  ostringstream script;

  script << "<?php\n";
  for (const auto& [name, value] : variables)
    script << "putenv(" << php_string(name + '=' + value) << ");\n";
  script << "$_SERVER['argv'] = ['occ', ";
  for (const string& argument : arguments)
    script << php_string(argument) << ", ";
  script
    << "];\n"
    << "$_SERVER['argc'] = count($_SERVER['argv']);\n"
    << "$argv = $_SERVER['argv'];\n"
    << "$argc = $_SERVER['argc'];\n"
    << "require getcwd() . '/console.php';\n";
  return run_php_script(environment.get_variable("APPLICATION_USER"), environment.get_variable("VAR_DIRECTORY"), script.str());
}

bool NextCloud::has_restored_content(const InstanceEnvironment& environment, const MysqlDatabase& database)
{
  const fs::path directory = environment.get_variable("VAR_DIRECTORY");

  if (!fs::exists(directory / "config" / "config.php"))
  {
    cerr << "the backup did not bring back config/config.php" << endl;
    return false;
  }
  if (!database.run_query("SELECT 1 FROM oc_appconfig LIMIT 1", database.database_name))
  {
    cerr << "the backup did not bring back the database" << endl;
    return false;
  }
  return true;
}
