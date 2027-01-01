#pragma once
#include "../live_instance_command.hpp"
#include <filesystem>

namespace Odoo
{
  std::filesystem::path find_odoo_bin();

  class LiveInstanceCommand : public ::LiveInstanceCommand
  {
  public:
    std::string_view application_type() const override
    {
      return "Odoo";
    }

    bool restart_service() const override;
  };
}

