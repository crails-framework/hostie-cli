#pragma once
#include "../backup_command.hpp"

namespace NextCloud
{
  class BackupCommand : public ::BackupCommand
  {
  public:
    std::string_view application_type() const override
    {
      return "NextCloud";
    }

    int run() override;
  protected:
    void append_backup_source_params(Crails::ExecutableCommand& command) const override;
    std::string default_backup_schedule() const override { return "30 3 * * *"; }
  };
}
