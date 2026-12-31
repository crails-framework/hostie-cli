#pragma once
#include "create.hpp"
#include "../restore_into_command.hpp"
#include "../databases/mysql.hpp"

namespace Wordpress
{
  class RestoreIntoCommand : public ::RestoreIntoCommand<Wordpress::CreateCommand, MysqlDatabase>
  {
    typedef ::RestoreIntoCommand<Wordpress::CreateCommand, MysqlDatabase> Super;
  public:
    bool initialize(int argc, const char** argv) override;
    bool post_install_actions(const MysqlDatabase&) override;
    void apply_restore_targets(Crails::ExecutableCommand&, const std::string& source_name, const MysqlDatabase&) const override;
  };
}
