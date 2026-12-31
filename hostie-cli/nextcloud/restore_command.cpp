#include "../database_reference.hpp"
#include "restore_command.hpp"
#include "maintenance.hpp"
#include "../databases/mysql.hpp"
#include "../hostie_variables.hpp"
#include "../isolation.hpp"
#include <crails/cli/process.hpp>
#include <cstdlib>
#include <iostream>
#include <sys/stat.h>

using namespace std;
using namespace NextCloud;
namespace fs = std::filesystem;

fs::path crails_backup_bin();

void NextCloud::RestoreCommand::options_description(boost::program_options::options_description& options) const
{
  InstanceCommand::options_description(options);
  options.add_options()
    ("id,i", boost::program_options::value<string>(), "id of the backup to restore");
}

static bool mysql_client(const string& program, const string& arguments)
{
  setenv("MYSQL_PWD", HostieVariables::global->variable("mysql_root").c_str(), 1);
  return system((program + " -u root " + arguments).c_str()) == 0;
}

static string quoted_path(const fs::path& path)
{
  ostringstream stream;
  stream << quoted(path.string());
  return stream.str();
}

int NextCloud::RestoreCommand::run()
{
  if (!options.count("id"))
  {
    cerr << "missing required option --id" << endl;
    return -1;
  }

  const string name = environment.get_project_name();
  const fs::path var_directory = environment.get_variable("VAR_DIRECTORY");
  const fs::path previous = var_directory.string() + ".before-restore";
  const fs::path dump = var_directory.string() + ".before-restore.sql";
  const Crails::DatabaseUrl url(environment.get_variable("DATABASE_URL").c_str());
  MysqlDatabase database;
  error_code error;

  database.from_url(url);
  database.database_options = "CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci";
  if (fs::exists(previous) || fs::exists(dump))
  {
    cerr << "an earlier restore was interrupted: check " << previous << " and " << dump << " first" << endl;
    return 1;
  }
  if (!set_maintenance_mode(environment, true))
    return 1;
  const mode_t mask = umask(077);
  const bool dumped = mysql_client("mysqldump", database.database_name + " > " + quoted_path(dump));
  umask(mask);
  if (!dumped)
  {
    cerr << "could not save the current database, nothing was changed" << endl;
    fs::remove(dump, error);
    set_maintenance_mode(environment, false);
    return 1;
  }
  fs::rename(var_directory, previous, error);
  if (error)
  {
    cerr << "could not move the instance aside: " << error.message() << endl;
    fs::remove(dump, error);
    set_maintenance_mode(environment, false);
    return 1;
  }

  // tables added since the backup must not survive the restore
  Crails::ExecutableCommand command;
  command.path = crails_backup_bin();
  command << "restore" << "-n" << name << "--id" << options["id"].as<string>()
          << "-f" << ("directory.vardir:" + var_directory.string())
          << "-d" << ("database.mysql." + database.database_name + ':' + database_reference(environment));
  bool restored = database.drop_database() && database.prepare_database();

  restored = restored && Crails::run_command(command)
    && has_restored_content(environment, database)
    && adopt_restored_files(environment)
    && point_config_to(environment, database)
    && Isolation::isolate_instance(environment);
  if (restored)
  {
    set_maintenance_mode(environment, false);
    // tells sync clients that the data went back in time
    occ(environment, "maintenance:data-fingerprint");
    fs::remove_all(previous, error);
    fs::remove(dump, error);
    cout << name << " restored" << endl;
    return 0;
  }

  cerr << "restore failed, putting " << name << " back as it was" << endl;
  fs::remove_all(var_directory, error);
  fs::rename(previous, var_directory, error);
  if (!error && database.drop_database() && database.prepare_database()
      && mysql_client("mysql", database.database_name + " < " + quoted_path(dump)))
  {
    fs::remove(dump, error);
    set_maintenance_mode(environment, false);
  }
  else
    cerr << "COULD NOT put " << name << " back: see " << previous << " and " << dump << endl;
  return 1;
}
