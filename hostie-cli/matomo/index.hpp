#pragma once
#include <crails/cli/command_index.hpp>
#include "create.hpp"
#include "list_command.hpp"
#include "remove_command.hpp"
#include "backup_command.hpp"
#include "restore_command.hpp"
#include "users_command.hpp"
#include "keycloak_command.hpp"
#include "../environment_command.hpp"

class MatomoIndex : public Crails::CommandIndex
{
public:
  MatomoIndex()
  {
    using namespace Matomo;
    add_command("list", []() { return std::make_shared<ListMatomoCommand>(); });
    add_command("config", []() { return std::make_shared<EnvironmentCommand<Matomo::LiveInstanceCommand>>(); });
    add_command("create", []() { return std::make_shared<CreateCommand>(); });
    add_command("remove", []() { return std::make_shared<RemoveCommand>(); });
    add_command("backup", []() { return std::make_shared<Matomo::BackupCommand>(); });
    add_command("restore", []() { return std::make_shared<Matomo::RestoreCommand>(); });
    add_command("site", []() { return std::make_shared<WebsiteCommand>(); });
    add_command("user", []() { return std::make_shared<UserCommand>(); });
    if (::Keycloak::configured())
      add_command("keycloak", []() { return std::make_shared<Matomo::KeycloakCommand>(); });
  }
};
