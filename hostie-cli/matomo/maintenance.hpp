#pragma once
#include <string>

class InstanceEnvironment;

namespace Matomo
{
  // Runs `php console <arguments>` as the instance's user
  bool console(const InstanceEnvironment&, const std::string& arguments);
  // Runs PHP code with Matomo loaded, with all rights, as the instance's user.
  // It is given on the standard input, along with any secret it holds.
  bool run_in_matomo(const InstanceEnvironment&, const std::string& code);

  // Reports are computed by cron, not while someone waits for a page
  bool install_archive_job(const InstanceEnvironment&, const std::string& url);
  void remove_jobs(const std::string& instance);
}
