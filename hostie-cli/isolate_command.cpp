#include "isolate_command.hpp"
#include "isolation.hpp"
#include "environment.hpp"
#include "list_command.hpp"
#include <iostream>

using namespace std;

void IsolateCommand::options_description(boost::program_options::options_description& options) const
{
  options.add_options()
    ("name,n", boost::program_options::value<string>(), "isolate only this instance");
}

int IsolateCommand::run()
{
  vector<string> names;
  vector<string> failures;

  if (options.count("name"))
    names.push_back(options["name"].as<string>());
  else
  {
    for (const auto& path : ListCommand::instance_environments())
    {
      if (path.extension() == ".env")
        names.push_back(path.stem().string());
    }
  }
  for (const string& name : names)
  {
    InstanceEnvironment environment;

    environment.set_project_name(name);
    if (!environment.already_exists())
    {
      cerr << "cannot find file " << environment.get_path() << endl;
      failures.push_back(name);
      continue ;
    }
    environment.load();
    cout << "isolating " << name << endl;
    try
    {
      if (!Isolation::isolate_instance(environment))
        failures.push_back(name);
    }
    catch (const exception& error)
    {
      cerr << error.what() << endl;
      failures.push_back(name);
    }
  }
  for (const string& name : failures)
    cerr << "NOT isolated: " << name << endl;
  cout << (names.size() - failures.size()) << '/' << names.size() << " instances isolated" << endl;
  return failures.empty() ? 0 : 1;
}
