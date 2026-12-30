#pragma once
#include "live_instance_command.hpp"
#include "isolation.hpp"
#include <crails/cli/process.hpp>
#include <filesystem>
#include <iostream>

std::filesystem::path crails_backup_bin();

class RestoreCommand : public ::LiveInstanceCommand
{
public:
  std::string_view description() const override
  {
    return "restore a backup using crails-backup";
  }

  void options_description(boost::program_options::options_description& options) const override
  {
    using namespace std;
    InstanceCommand::options_description(options);
    options.add_options()
      ("id,i", boost::program_options::value<string>(), "id of the backup to restore");
  }

  int run() override
  {
    using namespace std;
    Crails::ExecutableCommand command;

    if (!options.count("id"))
    {
      cerr << "missing required option --id" << endl;
      return -1;
    }
    command.path = crails_backup_bin();
    command << "restore" << "-n" << environment.get_project_name()
            << "--id" << options["id"].as<string>();
    cout << "+ " << command << endl;
    if (!Crails::run_command(command))
      return 1;
    // the backup may hold the ownership of before the instance was isolated
    if (environment.get_variable("HOSTIE_ISOLATED") == "1" && !Isolation::isolate_instance(environment))
      return 1;
    return 0;
  }
};
