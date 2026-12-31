#pragma once
#include "create.hpp"
#include "maintenance.hpp"
#include "../restore_into_command.hpp"
#include "../databases/mysql.hpp"

namespace NextCloud
{
  class RestoreIntoCommand : public ::RestoreIntoCommand<NextCloud::CreateCommand, MysqlDatabase>
  {
  public:
    std::string_view description() const override
    {
      return "creates a new nextcloud instance from a backup";
    }

    bool post_install_actions(const MysqlDatabase& database) override
    {
      std::error_code error;

      if (!options.count("backup-id"))
      {
        std::cerr << "missing required option --backup-id" << std::endl;
        return false;
      }
      // the code comes from the backup: mixed with another version's, it breaks
      for (const auto& entry : std::filesystem::directory_iterator(var_directory))
        std::filesystem::remove_all(entry.path(), error);
      // ownership first: isolation expects the files to be this instance's
      if (!restore_backup(database, options["backup-id"].as<unsigned long>())
          || !has_restored_content(environment, database)
          || !adopt_restored_files(environment))
        return false;
      return Isolation::isolate_instance(environment);
    }

    // nothing to install: the restored instance has to be told where it is now
    bool install_nextcloud(const InstanceUser&, const MysqlDatabase& database) override
    {
      return point_config_to(environment, database)
          && set_maintenance_mode(environment, false);
    }
  };
}
