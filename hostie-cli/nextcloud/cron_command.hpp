#pragma once
#include <crails/cli/command.hpp>

namespace NextCloud
{
  // For instances created before hostie installed their background job
  class CronCommand : public Crails::Command
  {
  public:
    std::string_view description() const override
    {
      return "add, remove or check the background job (of all instances, or --name)";
    }

    void options_description(boost::program_options::options_description& options) const override;
    int run() override;
  };
}
