#include "cron_command.hpp"
#include "maintenance.hpp"
#include "../environment.hpp"
#include "../list_command.hpp"
#include <iostream>

using namespace std;
using namespace NextCloud;

void CronCommand::options_description(boost::program_options::options_description& options) const
{
  options.add_options()
    ("name,n", boost::program_options::value<string>(), "instance name (all NextCloud instances by default)")
    ("action,a", boost::program_options::value<string>(), "add, remove or status (default)");
}

int CronCommand::run()
{
  const string action = options.count("action") ? options["action"].as<string>() : "status";
  vector<string> names;
  int failures = 0, found = 0;

  if (action != "add" && action != "remove" && action != "status")
  {
    cerr << "unknown action " << action << endl;
    return -1;
  }
  if (options.count("name"))
    names.push_back(options["name"].as<string>());
  else
  {
    for (const auto& path : ListCommand::instance_environments())
      if (path.extension() == ".env")
        names.push_back(path.stem().string());
  }
  for (const string& name : names)
  {
    InstanceEnvironment environment;
    error_code error;

    environment.set_project_name(name);
    environment.load();
    if (environment.get_variable("APPLICATION_TYPE") != "NextCloud")
      continue ;
    ++found;
    if (action == "add")
      failures += install_background_job(environment) ? 0 : 1;
    else if (action == "remove")
      filesystem::remove(background_job_path(name), error);
    cout << name << ": background job "
         << (filesystem::exists(background_job_path(name)) ? "installed" : "not installed") << endl;
  }
  if (options.count("name") && !found)
  {
    cerr << "no NextCloud instance named " << options["name"].as<string>() << endl;
    return 1;
  }
  return failures ? 1 : 0;
}
