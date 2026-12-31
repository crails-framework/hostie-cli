#include "cron.hpp"
#include "environment.hpp"
#include <crails/cli/filesystem.hpp>
#include <crails/cli/process.hpp>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace std;
namespace fs = std::filesystem;

string Cron::shell_quoted(const string& value)
{
  string result = "'";

  for (char c : value)
    result += c == '\'' ? string("'\\''") : string(1, c);
  return result + '\'';
}

static fs::path cron_directory()
{
#ifdef __FreeBSD__
  return "/usr/local/etc/cron.d";
#else
  return "/etc/cron.d";
#endif
}

// cron ignores files of cron.d with other characters than these in their name
string Cron::file_name(const string& instance)
{
  string result;

  for (unsigned char c : instance)
  {
    if (isalnum(c) || c == '-' || c == '_')
      result += c;
    else
      result += "_x" + to_string(static_cast<int>(c)) + '_';
  }
  return result;
}

fs::path Cron::job_path(const string& prefix, const string& instance)
{
  return cron_directory() / ("hostie-" + prefix + '-' + file_name(instance));
}

fs::path Cron::backup_job_path(const string& instance)
{
  return job_path("backup", instance);
}

bool Cron::write_job(const fs::path& path, const string& line)
{
  error_code error;

  fs::create_directories(path.parent_path(), error);
  ofstream stream(path);

  stream
    << "# managed by hostie-cli\n"
    << "SHELL=/bin/sh\n"
    << "PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin\n"
    << line << '\n';
  stream.close();
  fs::permissions(path,
    fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read,
    fs::perm_options::replace, error);
  if (!stream.good() || error)
    cerr << "could not write " << path << endl;
  return stream.good() && !error;
}

bool Cron::is_schedule(const string& schedule)
{
  istringstream stream(schedule);
  string field;
  int count = 0;

  // this ends up in root's cron: five fields and nothing else
  for (char c : schedule)
    if (!isalnum(static_cast<unsigned char>(c)) && c != '*' && c != '/' && c != ',' && c != '-' && c != ' ')
      return false;
  while (stream >> field)
    ++count;
  return count == 5;
}

static string hostie_executable()
{
  error_code error;
  const fs::path self = fs::read_symlink("/proc/self/exe", error);

  return error ? Crails::which("hostie-cli") : self.string();
}

bool Cron::install_backup_job(const InstanceEnvironment& environment, const string& type, const string& schedule)
{
  const string name = environment.get_project_name();
  const fs::path log = "/var/log/hostie-backup-" + file_name(name) + ".log";
  ostringstream line;
  error_code error;

  // the log holds command lines with database passwords: root only
  ofstream(log, ios::app).close();
  fs::permissions(log, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, error);
  line << schedule << " root ";
  for (const char* variable : {"HOSTIE_RC", "HOSTIE_ROOT_PATH"})
  {
    if (getenv(variable))
      line << variable << '=' << shell_quoted(getenv(variable)) << ' ';
  }
  line << shell_quoted(hostie_executable()) << ' ' << type << " backup --name " << shell_quoted(name)
       << " --action run >> " << shell_quoted(log.string()) << " 2>&1";
  return write_job(backup_job_path(name), line.str());
}
