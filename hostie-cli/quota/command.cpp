#include "command.hpp"
#include "../admin/usage.hpp"
#include "../environment.hpp"
#include "../hostie_variables.hpp"
#include <crails/cli/process.hpp>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

using namespace std;
namespace fs = std::filesystem;

namespace
{
  fs::path records_path()
  {
    return HostieVariables::global->variable_or("quota-directory", "/var/lib/hostie/quotas");
  }

  struct Group
  {
    unsigned long project_id = 0; // of the filesystem quota
    uintmax_t     quota = 0;      // bytes, 0 for none
    set<string>   instances;

    static optional<Group> load(const string& name)
    {
      ifstream stream(records_path() / name);
      Group group;
      string instance;

      if (!(stream >> group.project_id >> group.quota))
        return {};
      while (stream >> instance)
        group.instances.insert(instance);
      return group;
    }

    bool save(const string& name) const
    {
      ofstream stream(records_path() / name, ios::trunc);

      stream << project_id << '\n' << quota << '\n';
      for (const string& instance : instances)
        stream << instance << '\n';
      return stream.good();
    }

    static vector<string> names()
    {
      vector<string> result;
      error_code error;

      for (const auto& entry : fs::directory_iterator(records_path(), error))
        result.push_back(entry.path().filename().string());
      return result;
    }
  };

  InstanceEnvironment environment_of(const string& instance)
  {
    InstanceEnvironment environment;

    environment.set_project_name(instance);
    environment.load();
    return environment;
  }

  // "500M", "20G", "1T", or bytes
  optional<uintmax_t> parse_size(const string& value)
  {
    static const string units = "KMGT";
    size_t end = 0;
    uintmax_t result;

    if (value.empty() || !isdigit(static_cast<unsigned char>(value.front())))
      return {};
    try { result = stoull(value, &end); } catch (const exception&) { return {}; }
    if (end == value.size())
      return result;
    const size_t unit = units.find(static_cast<char>(toupper(static_cast<unsigned char>(value[end]))));

    if (unit == string::npos || end + 1 != value.size())
      return {};
    return result << (10 * (unit + 1));
  }

  bool tag_directory(const fs::path& directory, unsigned long project_id)
  {
    Crails::ExecutableCommand chattr, inherit;

    chattr.path = "chattr";
    chattr << "-R" << "-p" << to_string(project_id) << directory.string();
    // new files inherit the project of their folder: only folders take this flag
    inherit.path = "find";
    inherit << directory.string() << "-type" << "d" << "-exec" << "chattr" << "+P" << "{}" << "+";
    return Crails::run_command(chattr) && Crails::run_command(inherit);
  }

  // The limit of a project is set on the filesystem holding its files
  bool limit(const fs::path& directory, const Group& group)
  {
    string mount_point;
    Crails::ExecutableCommand findmnt, setquota;

    findmnt.path = "findmnt";
    findmnt << "-n" << "-o" << "TARGET" << "--target" << directory.string();
    if (!Crails::run_command(findmnt, mount_point))
      return false;
    mount_point.erase(mount_point.find_last_not_of(" \r\n") + 1);
    setquota.path = "setquota";
    setquota << "-P" << to_string(group.project_id)
             << "0" << to_string(group.quota / 1024) << "0" << "0" << mount_point;
    return Crails::run_command(setquota);
  }

  class QuotaCommand : public Crails::Command
  {
  public:
    void options_description(boost::program_options::options_description& desc) const override
    {
      desc.add_options()("name,n", boost::program_options::value<string>(), "quota group");
    }

  protected:
    string name() const
    {
      const string value = options.count("name") ? options["name"].as<string>() : string();
      const bool valid = !value.empty() && value.front() != '-' && all_of(value.begin(), value.end(), [](unsigned char c)
      {
        return isalnum(c) || c == '-' || c == '_';
      });

      if (!valid)
        cerr << "--name is required, made of letters, digits, `-` and `_`" << endl;
      return valid ? value : string();
    }
  };

  class SetQuota : public QuotaCommand
  {
  public:
    string_view description() const override { return "creates or changes a quota group"; }

    void options_description(boost::program_options::options_description& desc) const override
    {
      QuotaCommand::options_description(desc);
      desc.add_options()
        ("instance,i", boost::program_options::value<vector<string>>()->multitoken(), "instances of the group")
        ("quota,q", boost::program_options::value<string>(), "limit on their files, such as 20G (0 for none)");
    }

    int run() override
    {
      const string group_name = name();

      if (group_name.empty())
        return 1;
      error_code error;

      fs::create_directories(records_path(), error);
      Group group = Group::load(group_name).value_or(Group{next_project_id(), 0, {}});
      const Group before = group;

      if (options.count("quota"))
      {
        const auto quota = parse_size(options["quota"].as<string>());

        if (!quota)
        {
          cerr << "invalid size: " << options["quota"].as<string>() << endl;
          return 1;
        }
        group.quota = *quota;
      }
      if (options.count("instance"))
      {
        const auto instances = options["instance"].as<vector<string>>();

        group.instances = set<string>(instances.begin(), instances.end());
      }
      vector<fs::path> directories;

      for (const string& instance : group.instances)
      {
        const string directory = environment_of(instance).get_variable("VAR_DIRECTORY");

        if (!fs::is_directory(directory, error))
        {
          cerr << "no directory found for instance " << instance << endl;
          return 1;
        }
        directories.push_back(directory);
      }
      release(group_name, group, before);
      if (!group.save(group_name))
        return 1;
      // nothing to enforce, and nothing that was enforced
      if (group.quota == 0 && before.quota == 0)
        return 0;
      bool enforced = true;

      for (const fs::path& directory : directories)
        enforced = tag_directory(directory, group.project_id) && limit(directory, group) && enforced;
      if (enforced)
        return 0;
      cerr << "the quota is recorded but not enforced: the filesystem must be ext4 or xfs, mounted with "
           << "`prjquota` (ext4 first needs `tune2fs -O project,quota`)" << endl;
      return 3;
    }

  private:
    // An instance belongs to a single group
    static void release(const string& group_name, const Group& group, const Group& before)
    {
      for (const string& instance : before.instances)
      {
        const string directory = environment_of(instance).get_variable("VAR_DIRECTORY");

        if (!group.instances.count(instance) && !directory.empty() && before.quota > 0)
          tag_directory(directory, 0);
      }
      for (const string& other_name : Group::names())
      {
        auto other = Group::load(other_name);
        size_t removed = 0;

        if (other_name == group_name || !other)
          continue ;
        for (const string& instance : group.instances)
          removed += other->instances.erase(instance);
        if (removed && other->instances.empty())
          fs::remove(records_path() / other_name);
        else if (removed)
          other->save(other_name);
      }
    }

    static unsigned long next_project_id()
    {
      unsigned long highest = 10000;

      for (const string& group_name : Group::names())
      {
        if (const auto group = Group::load(group_name))
          highest = max(highest, group->project_id);
      }
      return highest + 1;
    }
  };

  class QuotaUsage : public QuotaCommand
  {
  public:
    string_view description() const override { return "prints as JSON the disk space (in bytes) used by a group"; }

    int run() override
    {
      const string group_name = name();
      const auto group = group_name.empty() ? nullopt : Group::load(group_name);

      if (!group)
      {
        cerr << "unknown quota group " << group_name << endl;
        return 1;
      }
      uintmax_t files = 0, databases = 0, logs = 0;
      bool complete = true;

      for (const string& instance : group->instances)
      {
        const InstanceEnvironment environment = environment_of(instance);
        const fs::path directory = environment.get_variable("VAR_DIRECTORY");
        const fs::path log_directory = fs::path("/var/log") / instance;
        const string database_url = environment.get_variable("DATABASE_URL");
        error_code error;

        if (fs::is_directory(directory, error))
          add(files, directory_usage(directory), complete);
        if (fs::is_directory(log_directory, error))
          add(logs, directory_usage(log_directory), complete);
        if (!database_url.empty())
          add(databases, database_usage(database_url), complete);
      }
      // `files` is what the quota limits
      cout << "{\"files\": " << files
           << ", \"databases\": " << databases
           << ", \"logs\": " << logs
           << ", \"complete\": " << (complete ? "true" : "false")
           << ", \"quota\": " << group->quota
           << "}" << endl;
      return 0;
    }

  private:
    static void add(uintmax_t& total, const UsageBytes& value, bool& complete)
    {
      if (value)
        total += *value;
      else
        complete = false;
    }
  };

  class ListGroups : public Crails::Command
  {
  public:
    string_view description() const override { return "displays the quota groups of this machine"; }

    int run() override
    {
      for (const string& group_name : Group::names())
        cout << group_name << endl;
      return 0;
    }
  };
}

QuotaIndex::QuotaIndex()
{
  add_command("list",  []() { return make_shared<ListGroups>(); });
  add_command("set",   []() { return make_shared<SetQuota>(); });
  add_command("usage", []() { return make_shared<QuotaUsage>(); });
}
