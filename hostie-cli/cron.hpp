#pragma once
#include <filesystem>
#include <string>

class InstanceEnvironment;

// The files hostie keeps in /etc/cron.d
namespace Cron
{
  // /etc/cron.d/hostie-<prefix>-<instance>
  std::filesystem::path job_path(const std::string& prefix, const std::string& instance);
  bool write_job(const std::filesystem::path&, const std::string& line);
  bool is_schedule(const std::string&);
  std::string shell_quoted(const std::string&);
  std::string file_name(const std::string& instance);

  // Backups of the types that schedule them through
  // `hostie-cli <type> backup --action run`
  std::filesystem::path backup_job_path(const std::string& instance);
  bool install_backup_job(const InstanceEnvironment&, const std::string& type, const std::string& schedule);
}
