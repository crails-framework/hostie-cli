#include "isolation.hpp"
#include "environment.hpp"
#include "hostie_variables.hpp"
#include "file_ownership.hpp"
#include "user.hpp"
#include "system.hpp"
#include "php.hpp"
#include "nginx/root.hpp"
#include "wordpress/sources.hpp"
#include <crails/cli/process.hpp>
#include <crails/utils/semantics.hpp>
#include <crails/read_file.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace std;
namespace fs = std::filesystem;

extern bool sudo;

static string web_user()  { return HostieVariables::global->variable_or("web-user", ""); }
static string web_group() { return HostieVariables::global->variable_or("web-group", ""); }

string Isolation::primary_group(const string& user)
{
  const passwd* entry = getpwnam(user.c_str());
  const group* found = entry ? getgrgid(entry->pw_gid) : nullptr;

  return found ? string(found->gr_name) : string();
}

bool Isolation::add_web_server_to_group(const string& group)
{
  const string user = web_user();
  ostringstream command;

  if (user.empty())
  {
    cerr << "warning: no web-user variable (run `hostie-cli wizard nginx`), the web server was not added to group " << group << endl;
    return true;
  }
  if (sudo) command << "sudo ";
#ifdef __FreeBSD__
  command << "pw groupmod \"" << group << "\" -m \"" << user << '"';
#else
  command << "usermod -a -G \"" << group << "\" \"" << user << '"';
#endif
  if (!Crails::run_command(command.str()))
  {
    cerr << "could not add " << user << " to group " << group << endl;
    return false;
  }
  // nginx reads its group list when it starts its workers
  if (!reload_service("nginx"))
    cerr << "warning: could not reload nginx, it won't read this instance until it is reloaded" << endl;
  return true;
}

static bool publish_entry(const fs::path& path)
{
  struct stat info;

  if (lstat(path.c_str(), &info) != 0)
    return false;
  if ((info.st_uid != 0 || info.st_gid != 0) && lchown(path.c_str(), 0, 0) != 0)
    return false;
  if (S_ISLNK(info.st_mode))
    return true;
  mode_t mode = (info.st_mode & 07777) | S_IRUSR | S_IRGRP | S_IROTH;

  mode &= ~(S_IWGRP | S_IWOTH);
  if (S_ISDIR(info.st_mode) || (info.st_mode & S_IXUSR))
    mode |= S_IXUSR | S_IXGRP | S_IXOTH;
  return chmod(path.c_str(), mode) == 0;
}

bool Isolation::publish_shared_source(const fs::path& source)
{
  error_code error;

  if (source.empty() || !fs::is_directory(source, error) || source == source.root_path())
  {
    cerr << "shared source directory not found: " << source << endl;
    return false;
  }
  // Changing owners takes root; without it, there is nothing this can do
  if (geteuid() != 0)
    return true;
  bool success = publish_entry(source);

  for (const auto& entry : fs::recursive_directory_iterator(source, error))
    success = publish_entry(entry.path()) && success;
  if (!success || error)
    cerr << "could not set the permissions of " << source << endl;
  return success && !error;
}

bool Isolation::restrict_directory(const fs::path& directory)
{
  error_code error;

  fs::permissions(directory,
    fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec,
    fs::perm_options::replace, error);
  if (error)
    cerr << "could not restrict " << directory << ": " << error.message() << endl;
  return !error;
}

// Walks through file descriptors and never follows a link: the instance owns
// these directories, and could swap one for a link while this runs as root.
// Files with several links are left alone (WordPress' root files are hard
// links to the shared source).
static bool regroup_directory(int fd, gid_t from, gid_t to)
{
  DIR* directory = fdopendir(fd);
  bool success = true;

  if (!directory)
  {
    close(fd);
    return false;
  }
  while (const dirent* entry = readdir(directory))
  {
    const string name = entry->d_name;
    struct stat info;

    if (name == "." || name == "..")
      continue ;
    if (fstatat(dirfd(directory), name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0)
    {
      success = false;
      continue ;
    }
    const bool shared_file = S_ISREG(info.st_mode) && info.st_nlink > 1;

    if (info.st_gid == from && !shared_file &&
        fchownat(dirfd(directory), name.c_str(), -1, to, AT_SYMLINK_NOFOLLOW) != 0)
      success = false;
    if (S_ISDIR(info.st_mode))
    {
      const int child = openat(dirfd(directory), name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);

      success = child >= 0 && regroup_directory(child, from, to) && success;
    }
  }
  closedir(directory);
  return success;
}

static bool regroup_tree(const fs::path& root, gid_t from, gid_t to)
{
  const int fd = open(root.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
  struct stat info;

  if (fd < 0 || fstat(fd, &info) != 0 || (info.st_gid == from && fchown(fd, -1, to) != 0))
  {
    if (fd >= 0) close(fd);
    return false;
  }
  return regroup_directory(fd, from, to);
}

// nginx refuses to follow links whose owner differs from their target's: the
// links to the shared source have to belong to root, like the source.
static void own_source_links(const fs::path& directory, const fs::path& source)
{
  error_code error;

  for (auto it = fs::recursive_directory_iterator(directory, error) ; it != fs::recursive_directory_iterator() ; it.increment(error))
  {
    if (it->is_symlink(error))
    {
      const fs::path target = fs::read_symlink(it->path(), error).lexically_normal();
      const fs::path relative = target.lexically_relative(source);

      if (!relative.empty() && *relative.begin() != "..")
        lchown(it->path().c_str(), 0, 0);
    }
  }
}

// Found from configuration only root can write, never from the instance's files
static fs::path shared_source_of(const InstanceEnvironment& environment)
{
  const string type = environment.get_variable("APPLICATION_TYPE");

  if (type == "Wordpress")
  {
    const string version = environment.get_variable("WORDPRESS_VERSION");
    const fs::path by_version = Wordpress::source_root() / version;

    if (!version.empty() && fs::is_directory(by_version))
      return by_version;
    return environment.get_variable("WORDPRESS_SRC");
  }
  if (type == "NextCloud")
  {
    if (getenv("NEXTCLOUD_DIRECTORY"))
      return fs::weakly_canonical(getenv("NEXTCLOUD_DIRECTORY"));
    return fs::weakly_canonical(HostieVariables::global->variable_or("nextcloud-source", "/opt/hostie/nextcloud-src"));
  }
  return fs::path();
}

static bool set_fpm_pool_group(const InstanceEnvironment& environment, const string& group)
{
  const fs::path path = fpm_pool_path(environment);
  string contents, line, result;
  bool has_mode = false, has_group = false;

  if (path.empty() || !Crails::read_file(path.string(), contents))
  {
    cerr << "could not read php-fpm pool " << path << endl;
    return false;
  }
  istringstream input(contents);

  while (getline(input, line))
  {
    if (line.starts_with("group = "))
    {
      line = "group = " + group;
      has_group = true;
    }
    has_mode = has_mode || line.starts_with("listen.mode");
    result += line + '\n';
  }
  if (!has_group)
  {
    cerr << "no group setting in " << path << endl;
    return false;
  }
  if (!has_mode)
    result += "listen.mode = 0660\n";
  ofstream stream(path);

  stream << result;
  stream.close();
  return stream.good() &&
    reload_service(HostieVariables::global->variable_or("php-fpm-service-name", "php-fpm"));
}

// Adds the directive to an existing site configuration, rather than generating
// it again, to keep what was changed in it (by certbot or an administrator).
static bool protect_site_links(const InstanceEnvironment& environment)
{
  const fs::path path = nginx_root_path() / "sites-enabled" / (Crails::underscore(environment.get_project_name()) + ".hostie");
  const string root_line = "root " + environment.get_variable("VAR_DIRECTORY") + ';';
  const string directive = "disable_symlinks if_not_owner from=$document_root;";
  string contents, line, result;
  bool after_server_name = false;

  if (!Crails::read_file(path.string(), contents) || contents.find(directive) != string::npos)
    return true; // no site yet: `nginx configure` will write the directive
  istringstream input(contents);

  while (getline(input, line))
  {
    const size_t start = line.find_first_not_of(" \t");
    const string trimmed = start == string::npos ? string() : line.substr(start);

    result += line + '\n';
    if (after_server_name && trimmed == root_line)
      result += line.substr(0, start) + directive + '\n';
    after_server_name = trimmed.starts_with("server_name ");
  }
  ofstream(path) << result;
  if (Crails::run_command("nginx -t") && reload_service("nginx"))
    return true;
  ofstream(path) << contents;
  cerr << "could not add symlink protection to " << path << ", left it as it was" << endl;
  return false;
}

bool Isolation::isolate_instance(InstanceEnvironment& environment)
{
  const string type = environment.get_variable("APPLICATION_TYPE");
  const string user = environment.get_variable("APPLICATION_USER");
  const fs::path var_directory = environment.get_variable("VAR_DIRECTORY");
  if (type == "Keycloak")
    return true; // runs from its own distribution
  const bool served = type == "Wordpress" || type == "NextCloud" || type == "Matomo" || type == "HTML";

  if (user.empty() || user == "root" || user == web_user() || Crails::uid_from_username(user) < 0)
  {
    cerr << "cannot isolate an instance running as user `" << user << '`' << endl;
    return false;
  }
  if (var_directory.empty() || !fs::is_directory(fs::symlink_status(var_directory)))
  {
    cerr << "runtime directory not found: " << var_directory << endl;
    return false;
  }
  // Applications behind a proxy: the web server does not read their files
  if (!served)
    return restrict_directory(var_directory);

  const fs::path source = shared_source_of(environment);
  const long web_gid = Crails::gid_from_groupname(web_group());
  InstanceUser instance;

  instance.name = instance.group = user;
  if (web_gid < 0)
  {
    cerr << "unknown web-group, run `hostie-cli wizard nginx`" << endl;
    return false;
  }
  if (source.empty() && (type == "Wordpress" || type == "NextCloud"))
  {
    cerr << "shared source directory not found for " << type << endl;
    return false;
  }
  // The order matters: the web server has to be able to read the files by the
  // time they change group.
  // Matomo and HTML instances have their own copy of their code
  if (!source.empty() && !publish_shared_source(source))
    return false;
  if (!instance.require() || !add_web_server_to_group(instance.group))
    return false;
  sleep(1); // nginx reloads asynchronously
  if (!regroup_tree(var_directory, web_gid, Crails::gid_from_groupname(instance.group)))
  {
    cerr << "could not change the group of every file in " << var_directory << endl;
    return false;
  }
  if (!source.empty())
    own_source_links(var_directory, source);
  if (type != "HTML")
  {
    if (!set_fpm_pool_group(environment, instance.group))
      return false;
  }
  if (!restrict_directory(var_directory) || !protect_site_links(environment))
    return false;
  environment.set_variable("HOSTIE_ISOLATED", "1");
  return environment.save();
}
