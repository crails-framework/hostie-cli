#pragma once
#include "live_instance_command.hpp"

namespace NextCloud
{
  // Puts the instance back exactly as it was when the backup was taken. What
  // it was before is kept aside until the backup is known to be in place.
  class RestoreCommand : public NextCloud::LiveInstanceCommand
  {
  public:
    std::string_view description() const override
    {
      return "restore a backup using crails-backup";
    }

    void options_description(boost::program_options::options_description& options) const override;
    int run() override;
  };
}
