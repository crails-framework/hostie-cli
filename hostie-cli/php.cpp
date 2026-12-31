#include "php.hpp"
#include "environment.hpp"
#include <crails/cli/process.hpp>
#include <crails/cli/with_path.hpp>

using namespace std;

string php_version()
{
  string php_version;
  string getter = "php --version | grep -e '^PHP' | cut -d' ' -f2 | cut -d'-' -f1 | cut -d'.' -f1,2";

  Crails::run_command({"sh", {{"-c", getter}}}, php_version);
  return php_version.substr(0, php_version.length() - 1);
}

filesystem::path fpm_pool_path(const InstanceEnvironment& environment)
{
  vector<filesystem::path> candidates{
    filesystem::path("/etc/php") / php_version() / "fpm" / "pool.d",
    filesystem::path("/etc/php-fpm.d"),
    filesystem::path("/usr/local/etc/php-fpm.d")
  };
  string filename = environment.get_project_name() + ".conf";

  for (const filesystem::path& candidate : candidates)
  {
    if (filesystem::is_directory(candidate))
      return candidate / filename;
  }
  return filesystem::path();
}

string php_string(const string& value)
{
  string result = "'";

  for (char c : value)
  {
    if (c == '\'' || c == '\\')
      result += '\\';
    result += c;
  }
  return result + '\'';
}

bool run_php_script(const string& user, const filesystem::path& directory, const string& script)
{
  Crails::WithPath path_lock(directory);
  Crails::ExecutableCommand command;

  command.path = "sudo";
  command << "-u" << user << "php";
  command.input = script;
  return Crails::run_command(command);
}
