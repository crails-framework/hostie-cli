#pragma once
#include "../backup_command.hpp"
#include "../database_reference.hpp"
#include <filesystem>
#include <sstream>

namespace Wordpress
{
  class BackupCommand : public ::BackupCommand
  {
  public:
    std::string_view application_type() const override
    {
      return "Wordpress";
    }

    void append_backup_source_params(Crails::ExecutableCommand& command) const override
    {
      using namespace std;
      filesystem::path var_directory = environment.get_variable("VAR_DIRECTORY");

      command
        << "-d" << database_reference(environment)
        << "-f" << ("vardir:" + (var_directory / "wp-content").string());
    }
  };
}
