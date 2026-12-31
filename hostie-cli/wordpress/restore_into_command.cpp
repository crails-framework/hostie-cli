#include "../database_reference.hpp"
#include "restore_into_command.hpp"
#include "folder_install.hpp"
#include "sources.hpp"
#include "../user.hpp"
#include "../isolation.hpp"
#include "../file_ownership.hpp"
#include <cctype>
#include <iostream>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

using namespace std;
namespace fs = std::filesystem;

// wp-config.php isn't part of a backup: the prefix has to be read back from the tables. A prefix is only accepted if it is safe to write into PHP.
static string find_table_prefix(const vector<string>& names)
{
  const set<string> tables(names.begin(), names.end());
  const string suffix = "options";
  string result;

  for (const string& table : tables)
  {
    if (!table.ends_with(suffix))
      continue ;
    const string prefix = table.substr(0, table.length() - suffix.length());
    bool safe = true;

    for (const char c : prefix)
      safe = safe && (isalnum(static_cast<unsigned char>(c)) || c == '_');
    // plugins and multisite have other *options tables: keep the shortest prefix that also has the core tables
    if (safe && tables.count(prefix + "users") && tables.count(prefix + "posts") &&
        (result.empty() || prefix.length() < result.length()))
      result = prefix;
  }
  return result;
}

// The archive restores the owners the files had in the instance it was taken from. What belonged to root stays with root, the rest goes to the new user.
static bool adopt_entry(const fs::path& path, uid_t uid, gid_t gid)
{
  struct stat info;

  if (lstat(path.c_str(), &info) != 0)
    return false;
  // hard links are shared with the WordPress source
  if (S_ISREG(info.st_mode) && info.st_nlink > 1)
    return true;
  if (S_ISLNK(info.st_mode))
  {
    error_code error;
    const fs::path target = fs::read_symlink(path, error).lexically_normal();
    const fs::path relative = target.lexically_relative(Wordpress::source_root());

    // nginx only follows a link to the shared source if both are root's
    if (!error && !relative.empty() && *relative.begin() != "..")
      return lchown(path.c_str(), 0, 0) == 0;
  }
  if (info.st_uid == 0 && info.st_gid == 0)
    return true;
  return lchown(path.c_str(), info.st_uid == 0 ? 0 : uid, info.st_gid == 0 ? 0 : gid) == 0;
}

static bool adopt_tree(const fs::path& directory, const InstanceUser& user)
{
  const long uid = Crails::uid_from_username(user.name);
  const long gid = Crails::gid_from_groupname(user.group);
  error_code error;
  bool success = uid >= 0 && gid >= 0 && adopt_entry(directory, uid, gid);

  // does not descend into symlinks
  for (auto it = fs::recursive_directory_iterator(directory, error) ;
       success && !error && it != fs::recursive_directory_iterator() ;
       it.increment(error))
    success = adopt_entry(it->path(), uid, gid);
  return success && !error;
}

namespace Wordpress
{

bool RestoreIntoCommand::initialize(int argc, const char** argv)
{
  if (!Super::initialize(argc, argv))
    return false;
  if (!options.count("backup-id"))
  {
    cerr << "missing required option --backup-id" << endl;
    return false;
  }
  return true;
}

void RestoreIntoCommand::apply_restore_targets(Crails::ExecutableCommand& command, const string& source_name, const MysqlDatabase& database) const
{
  // WordPress backups hold wp-content only (see Wordpress::BackupCommand)
  command << "-f" << ("directory.vardir:" + (var_directory / "wp-content").string())
          << "-d" << ("database." + string(MysqlDatabase::backup_key) + '.' + source_name + ':' + database_reference(environment));
}

bool RestoreIntoCommand::post_install_actions(const MysqlDatabase& database)
{
  InstanceUser user;

  if (!load_user(user, options) || !restore_backup(database, options["backup-id"].as<unsigned long>()))
    return false;
  const string table_prefix = find_table_prefix(database.table_names());

  if (table_prefix.empty())
  {
    cerr << "the backup did not restore any WordPress database" << endl;
    return false;
  }
  // The archive may have put links to the sources of another machine or version in place of this instance's own.
  return prepare_wordpress(user)
      && adopt_tree(var_directory / "wp-content", user)
      && generate_wp_config(user, database, table_prefix)
      && Isolation::isolate_instance(environment);
}

}
