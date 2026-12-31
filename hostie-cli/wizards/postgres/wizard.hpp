#pragma once
#include <crails/utils/random_string.hpp>
#include <crails/cli/process.hpp>
#include <sstream>
#include <iostream>
#include "../../databases/postgres.hpp"

template<typename WIZARD_BASE>
class PostgresWizard : public WIZARD_BASE
{
  typedef WIZARD_BASE Super;
  HostieVariables& store;
  std::string password;
public:
  PostgresWizard() : store(*HostieVariables::global) {}

  bool is_installed() const { return store.has_variable("postgres_root"); }

  int run()
  {
    using namespace std;
    if (Super::install_requirements())
    {
      password = Crails::generate_random_string(PostgresDatabase::password_charset, 12);
      store.variable("postgres_root", password);
      if (start_service() && alter_postgres_user())
      {
        store.save();
        return 0;
      }
      else
        cerr << "failed to alter postgres root user" << endl;
    }
    return -1;
  }

  virtual bool start_service() = 0;

  bool alter_postgres_user()
  {
    return run_sql_query("ALTER USER postgres WITH PASSWORD '" + password + "';");
  }

  bool run_sql_query(const std::string_view query)
  {
    using namespace std;
    Crails::ExecutableCommand command;

    command.path = "su";
    command << "postgres" << "-c" << "psql -v ON_ERROR_STOP=1";
    command.input = string(query) + '\n';
    return Crails::run_command(command);
  }
};
