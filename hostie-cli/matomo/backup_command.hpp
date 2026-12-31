#pragma once
#include "../backup_command.hpp"
#include "../database_reference.hpp"
#include "../cron.hpp"
#include <iostream>

namespace Matomo
{
  class BackupCommand : public ::BackupCommand
  {
  public:
    std::string_view application_type() const override
    {
      return "Matomo";
    }

    int run() override
    {
      using namespace std;
      const string action = options.count("action") ? options["action"].as<string>() : "list";
      const string name = environment.get_project_name();
      error_code error;

      // scheduled backups go through hostie, like NextCloud's
      if (action == "add")
      {
        const string schedule = options.count("schedule") ? options["schedule"].as<string>() : default_backup_schedule();

        if (!Cron::is_schedule(schedule))
        {
          cerr << "invalid schedule `" << schedule << "` (expected five cron fields)" << endl;
          return 1;
        }
        return Cron::install_backup_job(environment, "matomo", schedule) ? 0 : 1;
      }
      if (action == "remove")
      {
        filesystem::remove(Cron::backup_job_path(name), error);
        return error ? 1 : 0;
      }
      if (action == "status")
      {
        const bool scheduled = filesystem::exists(Cron::backup_job_path(name));

        cout << (scheduled ? "scheduled" : "not scheduled") << endl;
        return scheduled ? 0 : 1;
      }
      return ::BackupCommand::run();
    }

  protected:
    void append_backup_source_params(Crails::ExecutableCommand& command) const override
    {
      // the whole instance: its code (plugins included) has to match its database
      command
        << "-d" << database_reference(environment)
        << "-f" << ("vardir:" + environment.get_variable("VAR_DIRECTORY"));
    }

    std::string default_backup_schedule() const override { return "30 2 * * *"; }
  };
}
