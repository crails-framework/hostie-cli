#include "../redaction.hpp"
#include <crails/cli/process.hpp>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <cstdlib>
#include "mysql.hpp"
#include "../hostie_variables.hpp"
#include "sql_helpers.hpp"

using namespace std;

const string MysqlDatabase::password_charset = "abcdefghijklmnopqrstuvwxyz"
                                               "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                               "0123456789-_";

void MysqlDatabase::from_url(const Crails::DatabaseUrl& url)
{
  user = url.username;
  password = url.password;
  database_name = url.database_name;
  hostname = url.hostname;
  port = url.port;
}

Crails::DatabaseUrl MysqlDatabase::get_url() const
{
  Crails::DatabaseUrl url;

  url.type = "mysql";
  url.hostname = hostname;
  url.username = user;
  url.password = password;
  url.database_name = database_name;
  url.port = port;
  return url;
}

Crails::ExecutableCommand MysqlDatabase::sql_query_command(const string_view query, const string_view db_name) const
{
  Crails::ExecutableCommand command;

  const string mysql_username = "root";
  const string mysql_password = HostieVariables::global->variable("mysql_root");

  setenv("MYSQL_PWD", mysql_password.c_str(), 1);
  command.path = "mysql";
  command
    << "-u" << mysql_username
  //<< "-h" << hostname
    << "-P" << to_string(port);
  if (db_name.length())
    command << "-D" << db_name;
  command << "-e" << query;
  cerr << "sql query: " << redact_secrets(query) << endl;
  return command;
}

bool MysqlDatabase::run_query(const string_view query, const string_view db_name) const
{
  Crails::ExecutableCommand command = sql_query_command(query, db_name);

  return Crails::run_command(command);
}

optional<uint64_t> MysqlDatabase::disk_usage() const
{
  string output;
  string query =
    "SELECT CAST(COALESCE(SUM(data_length + index_length), 0) AS UNSIGNED) "
    "FROM information_schema.tables "
    "WHERE table_schema = " + sql_string_literal(database_name, true);

  if (Crails::run_command(sql_query_command(string_view(query)), output))
    return parse_trailing_integer(output);
  cerr << "failed to measure the size of database " << database_name << endl;
  return nullopt;
}

bool MysqlDatabase::user_exists() const
{
  string output;
  string query = "SELECT COUNT(User) FROM mysql.user WHERE User='" + user + '\'';

  if (Crails::run_command(sql_query_command(string_view(query)), output))
    return output.find('1') != string::npos;
  return false;
}

bool MysqlDatabase::prepare_user() const
{
  string query;

  if (!user_exists())
    query = "CREATE USER '" + user + "'@'localhost' IDENTIFIED BY '" + password + "';";
  else
    query = "ALTER USER '" + user + "'@'localhost' IDENTIFIED BY '" + password + "';";
  return run_query(string_view(query));
}

bool MysqlDatabase::prepare_database() const
{
  string create_query;
  string grant_query;

  create_query = "CREATE DATABASE " + database_name + ' ' + database_options + ';';
  if (run_query(create_query))
  {
    grant_query = "GRANT ALL PRIVILEGES ON " + database_name + ".* TO '" + user + "'@'localhost';";
    if (run_query(grant_query))
    {
      run_query("FLUSH PRIVILEGES");
      return true;
    }
    else
      cerr << "failed to grant user " << user << " permissions on database " << database_name << endl;
  }
  else
    cerr << "failed to create database " << database_name << endl;
  return false;
}

bool MysqlDatabase::drop_database() const
{
  string query = "DROP DATABASE " + database_name + ';';

  if (run_query(query))
    return true;
  else
    cerr << "failed to drop database " << database_name << endl;
  return false;
}

std::vector<string> MysqlDatabase::table_names() const
{
  std::vector<string> names;
  string output, line;

  if (Crails::run_command(sql_query_command("SHOW TABLES", database_name), output))
  {
    istringstream stream(output);

    while (getline(stream, line))
      names.push_back(line);
    if (!names.empty()) // the first line is the column header
      names.erase(names.begin());
  }
  return names;
}
