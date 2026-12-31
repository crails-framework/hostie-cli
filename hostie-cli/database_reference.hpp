#pragma once
#include "environment.hpp"
#include <string>

// What crails-backup is given in place of a database url: it reads the url,
// password included, from the DATABASE_URL of this file.
inline std::string database_reference(const InstanceEnvironment& environment)
{
  return "env:" + environment.get_path().string();
}
