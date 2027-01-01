#include "instance.hpp"
#include "../backup_command.hpp"
#include "../restore_command.hpp"
#include "../database_reference.hpp"
#include "../environment_command.hpp"
#include "../list_command.hpp"
#include "../hostie_variables.hpp"
#include "../service.hpp"
#include <crails/cli/process.hpp>
#include <crails/read_file.hpp>
#include <filesystem>
#include <iostream>

using namespace std;

namespace
{
  const char* instance_name = "keycloak";
  const char* url_file = "conf/hostie-keycloak-url";

  // `--name` can be left out: there is only one
  template<typename PARENT>
  class Single : public PARENT
  {
  public:
    string_view application_type() const override { return "Keycloak"; }

    bool initialize(int argc, const char** argv) override
    {
      vector<const char*> arguments(argv, argv + argc);

      for (const char* argument : arguments)
      {
        if (string_view(argument).starts_with("-n") || string_view(argument).starts_with("--name"))
          return PARENT::initialize(argc, argv);
      }
      arguments.push_back("--name");
      arguments.push_back(instance_name);
      return PARENT::initialize(arguments.size(), arguments.data());
    }
  };

  class KeycloakBackup : public Single<::BackupCommand>
  {
  public:
    int run() override
    {
      if (environment.get_variable("DATABASE_URL").empty())
      {
        cerr << "run `hostie-cli wizard keycloak` once more before backing keycloak up" << endl;
        return 1;
      }
      return Single<::BackupCommand>::run();
    }

  protected:
    void append_backup_source_params(Crails::ExecutableCommand& command) const override
    {
      const filesystem::path home = environment.get_variable("KEYCLOAK_HOME");

      // keycloak.conf is not included: the wizard writes it for each machine
      command
        << "-d" << database_reference(environment)
        // one `-f` each: crails-backup ignores what follows the first value
        << "-f" << ("url:" + (home / url_file).string())
        << "-f" << ("providers:" + (home / "providers").string())
        << "-f" << ("themes:" + (home / "themes").string());
    }

    string default_backup_schedule() const override { return "15 3 * * *"; }
  };

  class KeycloakRestore : public Single<::RestoreCommand>
  {
  public:
    int run() override
    {
      if (!options.count("id"))
      {
        cerr << "missing required option --id" << endl;
        return -1;
      }
      const filesystem::path home = environment.get_variable("KEYCLOAK_HOME");
      SystemService service;
      Crails::ExecutableCommand command;
      bool success;

      service.app_name = instance_name;
      command.path = crails_backup_bin();
      // into this machine's database and distribution, whichever they were taken from
      command
        << "restore" << "-n" << instance_name << "--id" << options["id"].as<string>()
        << "-d" << ("database.mysql.keycloak:" + database_reference(environment))
        << "-f" << ("file.url:" + (home / url_file).string())
        << "-f" << ("directory.providers:" + (home / "providers").string())
        << "-f" << ("directory.themes:" + (home / "themes").string());
      service.stop();
      success = Crails::run_command(command)
             && Crails::run_command({"chown", {"-R", "keycloak:keycloak",
                  (home / "providers").string(), (home / "themes").string()}})
             && restore_url(home);
      return service.start() && success ? 0 : 1;
    }

  private:
    // the secret hostie-cli signs in with is part of the restored database
    static bool restore_url(const filesystem::path& home)
    {
      string url;

      if (!Crails::read_file((home / url_file).string(), url))
        return false;
      url.erase(url.find_last_not_of(" \r\n") + 1);
      HostieVariables::global->variable("keycloak-url", url);
      HostieVariables::global->save();
      return true;
    }
  };

  class KeycloakStatus : public Single<::LiveInstanceCommand>
  {
  public:
    string_view description() const override { return "prints whether keycloak is running"; }

    int run() override
    {
      SystemService service;

      service.app_name = instance_name;
      cout << (service.running() ? "running" : "stopped") << endl;
      return 0;
    }
  };

  class KeycloakConfig : public Single<EnvironmentCommand<::LiveInstanceCommand>>
  {
  };

  struct KeycloakInstances { static constexpr const char* name = "Keycloak"; };
}

KeycloakIndex::KeycloakIndex()
{
  add_command("list",    []() { return make_shared<ListByTypeCommand<KeycloakInstances>>(); });
  add_command("config",  []() { return make_shared<KeycloakConfig>(); });
  add_command("status",  []() { return make_shared<KeycloakStatus>(); });
  add_command("backup",  []() { return make_shared<KeycloakBackup>(); });
  add_command("restore", []() { return make_shared<KeycloakRestore>(); });
}
