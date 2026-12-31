#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <crails/database_url.hpp>
#include <crails/cli/process.hpp>

struct MysqlDatabase
{
  static constexpr std::string_view backup_key = "mysql";

  std::string user, password;
  std::string database_name;
  std::string hostname = "127.0.0.1";
  std::string database_options;
  unsigned short port = 3306;

  static const std::string password_charset;

  void from_url(const Crails::DatabaseUrl&);
  Crails::DatabaseUrl get_url() const;

  bool user_exists() const;
  bool prepare_user() const;
  bool prepare_database() const;
  bool drop_database() const;

  bool run_query(const std::string_view, const std::string_view database = "") const;
  std::optional<std::uint64_t> disk_usage() const;
  std::vector<std::string> table_names() const;

private:
  Crails::ExecutableCommand sql_query_command(const std::string_view, const std::string_view database = "") const;
};
