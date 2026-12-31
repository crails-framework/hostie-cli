#include "maintenance.hpp"
#include "../cron.hpp"
#include "../environment.hpp"
#include "../php.hpp"
#include <cstdlib>
#include <iostream>

using namespace std;
using Cron::shell_quoted;
namespace fs = std::filesystem;

bool Matomo::console(const InstanceEnvironment& environment, const string& arguments)
{
  const string command =
    "cd " + shell_quoted(environment.get_variable("VAR_DIRECTORY")) +
    " && sudo -u " + shell_quoted(environment.get_variable("APPLICATION_USER")) +
    " php console " + arguments;

  cout << "+ " << command << endl;
  return system(command.c_str()) == 0;
}

bool Matomo::run_in_matomo(const InstanceEnvironment& environment, const string& code)
{
  const string script =
    "<?php\n"
    "define('PIWIK_DOCUMENT_ROOT', getcwd());\n"
    "define('PIWIK_INCLUDE_PATH', PIWIK_DOCUMENT_ROOT);\n"
    "require PIWIK_INCLUDE_PATH . '/core/bootstrap.php';\n"
    "try {\n"
    "  (new \\Piwik\\Application\\Environment(null))->init();\n"
    "  \\Piwik\\Plugin\\Manager::getInstance()->loadActivatedPlugins();\n"
    "  \\Piwik\\Access::getInstance();\n"
    "  \\Piwik\\Access::doAsSuperUser(function () {\n"
    + code +
    "  });\n"
    "} catch (\\Throwable $error) {\n"
    "  fwrite(STDERR, $error->getMessage() . \"\\n\");\n"
    "  exit(1);\n"
    "}\n"
    "exit(0);\n";

  return run_php_script(environment.get_variable("APPLICATION_USER"), environment.get_variable("VAR_DIRECTORY"), script);
}

bool Matomo::install_archive_job(const InstanceEnvironment& environment, const string& url)
{
  const string directory = environment.get_variable("VAR_DIRECTORY");

  return Cron::write_job(
    Cron::job_path("matomo", environment.get_project_name()),
    "5 * * * * " + environment.get_variable("APPLICATION_USER")
      + " php " + shell_quoted(directory + "/console") + " core:archive --url=" + shell_quoted(url)
      + " > /dev/null"
  );
}

void Matomo::remove_jobs(const string& instance)
{
  error_code error;

  fs::remove(Cron::job_path("matomo", instance), error);
  fs::remove(Cron::backup_job_path(instance), error);
}
