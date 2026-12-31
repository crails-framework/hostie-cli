#include "../database_reference.hpp"
#include "backup_command.hpp"
#include "maintenance.hpp"
#include <iostream>

using namespace std;
using namespace NextCloud;

void NextCloud::BackupCommand::append_backup_source_params(Crails::ExecutableCommand& command) const
{
  command
    << "-d" << database_reference(environment)
    << "-f" << ("vardir:" + environment.get_variable("VAR_DIRECTORY"));
}

int NextCloud::BackupCommand::run()
{
  const string action = options.count("action") ? options["action"].as<string>() : "list";
  const string name = environment.get_project_name();
  error_code error;

  if (action == "add")
  {
    const string schedule = options.count("schedule") ? options["schedule"].as<string>() : default_backup_schedule();

    if (!is_cron_schedule(schedule))
    {
      cerr << "invalid schedule `" << schedule << "` (expected five cron fields)" << endl;
      return 1;
    }
    return install_backup_job(environment, schedule) ? 0 : 1;
  }
  if (action == "remove")
  {
    filesystem::remove(backup_job_path(name), error);
    return error ? 1 : 0;
  }
  if (action == "status")
  {
    const bool scheduled = filesystem::exists(backup_job_path(name));

    cout << (scheduled ? "scheduled" : "not scheduled") << endl;
    return scheduled ? 0 : 1;
  }
  if (action == "run")
  {
    // without maintenance mode, files and database could disagree
    if (!set_maintenance_mode(environment, true))
      return 1;
    int status = 1;

    try { status = ::BackupCommand::run(); }
    catch (const exception& e) { cerr << e.what() << endl; }
    if (!set_maintenance_mode(environment, false))
    {
      cerr << "WARNING: " << name << " is still in maintenance mode" << endl;
      return 1;
    }
    return status;
  }
  return ::BackupCommand::run();
}
