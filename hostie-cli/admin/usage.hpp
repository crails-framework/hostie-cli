#pragma once
#include "../instance_command.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>

// In bytes, empty when it could not be measured
typedef std::optional<std::uintmax_t> UsageBytes;

UsageBytes directory_usage(const std::filesystem::path&);
UsageBytes database_usage(const std::string& database_url);

class UsageCommand : public InstanceCommand
{
public:
  std::string_view description() const override
  {
    return "prints as JSON the disk space (in bytes) used by an instance";
  }

  int run() override;
};
