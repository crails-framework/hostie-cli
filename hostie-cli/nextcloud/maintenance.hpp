#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <map>

class InstanceEnvironment;
class MysqlDatabase;

// What a NextCloud instance needs besides its files and database
namespace NextCloud
{
  // Runs `php occ <arguments>` as the instance's user
  bool occ(const InstanceEnvironment&, const std::string& arguments);
  bool occ_with_secrets(const InstanceEnvironment&, const std::vector<std::string>& arguments, const std::map<std::string, std::string>& variables = {});
  bool set_maintenance_mode(const InstanceEnvironment&, bool enabled);

  // Files of /etc/cron.d: one for the background tasks, one for backups
  std::filesystem::path background_job_path(const std::string& instance);
  std::filesystem::path backup_job_path(const std::string& instance);
  bool install_background_job(const InstanceEnvironment&);
  bool install_backup_job(const InstanceEnvironment&, const std::string& schedule);
  void remove_jobs(const std::string& instance);
  bool is_cron_schedule(const std::string&);

  // After a restore: the files belong to this instance, and config.php points
  // to this instance's database and data directory
  bool adopt_restored_files(const InstanceEnvironment&);
  bool point_config_to(const InstanceEnvironment&, const MysqlDatabase&);
  bool has_restored_content(const InstanceEnvironment&, const MysqlDatabase&);
}
