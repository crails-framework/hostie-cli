#include "maintenance.hpp"
#include "../environment.hpp"
#include "../databases/mysql.hpp"
#include <crails/cli/filesystem.hpp>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unistd.h>

using namespace std;
namespace fs = std::filesystem;

static string shell_quoted(const string& value)
{
  string result = "'";

  for (char c : value)
    result += c == '\'' ? string("'\\''") : string(1, c);
  return result + '\'';
}

static string php_string(const string& value)
{
  string result = "'";

  for (char c : value)
  {
    if (c == '\'' || c == '\\')
      result += '\\';
    result += c;
  }
  return result + '\'';
}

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

static fs::path cron_directory()
{
#ifdef __FreeBSD__
  return "/usr/local/etc/cron.d";
#else
  return "/etc/cron.d";
#endif
}

// cron ignores files of cron.d with other characters than these in their name
static string cron_file_name(const string& instance)
{
  string result;

  for (unsigned char c : instance)
  {
    if (isalnum(c) || c == '-' || c == '_')
      result += c;
    else
      result += "_x" + to_string(static_cast<int>(c)) + '_';
  }
  return result;
}

fs::path NextCloud::background_job_path(const string& instance)
{
  return cron_directory() / ("hostie-nextcloud-" + cron_file_name(instance));
}

fs::path NextCloud::backup_job_path(const string& instance)
{
  return cron_directory() / ("hostie-backup-" + cron_file_name(instance));
}

static bool write_cron_file(const fs::path& path, const string& line)
{
  error_code error;

  fs::create_directories(path.parent_path(), error);
  ofstream stream(path);

  stream
    << "# managed by hostie-cli\n"
    << "SHELL=/bin/sh\n"
    << "PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin\n"
    << line << '\n';
  stream.close();
  fs::permissions(path,
    fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read,
    fs::perm_options::replace, error);
  if (!stream.good() || error)
    cerr << "could not write " << path << endl;
  return stream.good() && !error;
}

bool NextCloud::install_background_job(const InstanceEnvironment& environment)
{
  const string directory = environment.get_variable("VAR_DIRECTORY");
  const string user = environment.get_variable("APPLICATION_USER");
  const bool written = write_cron_file(
    background_job_path(environment.get_project_name()),
    "*/5 * * * * " + user + " php -f " + shell_quoted(directory + "/cron.php")
  );

  // tells NextCloud that cron runs its tasks, rather than page visits
  return written && occ(environment, "background:cron");
}

bool NextCloud::is_cron_schedule(const string& schedule)
{
  istringstream stream(schedule);
  string field;
  int count = 0;

  // this ends up in root's cron: five fields and nothing else
  for (char c : schedule)
    if (!isalnum(static_cast<unsigned char>(c)) && c != '*' && c != '/' && c != ',' && c != '-' && c != ' ')
      return false;
  while (stream >> field)
    ++count;
  return count == 5;
}

static string hostie_executable()
{
  error_code error;
  const fs::path self = fs::read_symlink("/proc/self/exe", error);

  return error ? Crails::which("hostie-cli") : self.string();
}

bool NextCloud::install_backup_job(const InstanceEnvironment& environment, const string& schedule)
{
  const string name = environment.get_project_name();
  const fs::path log = "/var/log/hostie-backup-" + cron_file_name(name) + ".log";
  ostringstream line;
  error_code error;

  // the log holds command lines with database passwords: root only
  ofstream(log, ios::app).close();
  fs::permissions(log, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, error);
  line << schedule << " root ";
  for (const char* variable : {"HOSTIE_RC", "HOSTIE_ROOT_PATH"})
  {
    if (getenv(variable))
      line << variable << '=' << shell_quoted(getenv(variable)) << ' ';
  }
  line << shell_quoted(hostie_executable()) << " nextcloud backup --name " << shell_quoted(name)
       << " --action run >> " << shell_quoted(log.string()) << " 2>&1";
  return write_cron_file(backup_job_path(name), line.str());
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
  const string command = "sudo -u " + shell_quoted(environment.get_variable("APPLICATION_USER")) + " php";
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
  // given on stdin: the password does not show up in the process list
  FILE* php = popen(command.c_str(), "w");

  if (!php)
    return false;
  const string source = script.str();
  const bool written = fwrite(source.data(), 1, source.size(), php) == source.size();

  return pclose(php) == 0 && written;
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
