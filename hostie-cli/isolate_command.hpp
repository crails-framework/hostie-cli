#pragma once
#include <crails/cli/command.hpp>

class IsolateCommand : public Crails::Command
{
public:
  std::string_view description() const override
  {
    return "give each instance its own group (all of them, or --name)";
  }

  void options_description(boost::program_options::options_description& options) const override;
  int run() override;
};
