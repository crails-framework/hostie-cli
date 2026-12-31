#pragma once
#include "../list_command.hpp"

struct MatomoListTrait
{
  static constexpr const char* name = "Matomo";
};

typedef ListByTypeCommand<MatomoListTrait> ListMatomoCommand;
