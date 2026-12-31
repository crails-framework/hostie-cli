#pragma once
#include "live_instance_command.hpp"
#include "maintenance.hpp"
#include "../redaction.hpp"
#include "../keycloak/integration.hpp"
#include "../databases/mysql.hpp"
#include "../user.hpp"
#include "../phpfpm_creator.hpp"
#include "../nginx/remove_command.hpp"
#include <iostream>
#include <filesystem>
#include <unistd.h>

namespace Matomo
{
  class RemoveCommand : public Matomo::LiveInstanceCommand
  {
  public:
    std::string_view description() const override
    {
      return "permanently remove an instance";
    }

    int run() override
    {
      using namespace std;
      MysqlDatabase database;
      InstanceUser user;
      const string database_url = environment.get_variable("DATABASE_URL");

      user.name = environment.get_variable("APPLICATION_USER");
      // first: nothing must run for this instance while it goes away
      cerr << "removing archiving and backup jobs" << endl;
      remove_jobs(environment.get_project_name());
      cerr << "removing nginx site" << endl;
      Nginx::remove_site(environment.get_project_name());
      cerr << "dropping database " << redact_secrets(database_url) << endl;
      database.from_url(string_view(database_url));
      database.drop_database();
      Keycloak::forget_instance(environment);
      // first, so that no PHP process of the instance keeps its user in use
      cerr << "removing php-fpm pool" << endl;
      if (!filesystem::remove(fpm_pool_path()) || !PhpFpmCreator::restart_php_fpm())
        return -1;
      sleep(1); // php-fpm reloads asynchronously
      cerr << "removing environment file" << endl;
      if (!filesystem::remove(environment.get_path()))
        return -1;
      cerr << "removing var directory" << endl;
      if (!filesystem::remove_all(environment.get_variable("VAR_DIRECTORY")))
        return -1;
      cerr << "removing user" << endl;
      if (!user.delete_user())
        return -1;
      cerr << "wiping backups" << endl;
      wipe_backups();
      return 0;
    }
  };
}
