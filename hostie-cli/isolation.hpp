#pragma once
#include <filesystem>
#include <string>

class InstanceEnvironment;

// Instances are kept apart by Unix permissions: each one runs as its own user
// AND group, and its directory is closed to everybody else. The web server
// reads the files it serves because its user is a member of each of those
// groups (and no instance is a member of the web server's group).
namespace Isolation
{
  // The primary group of a user ("" if it cannot be found)
  std::string primary_group(const std::string& user);

  // Adds the web server's user to `group`, and reloads nginx so that its workers get the new membership.
  bool add_web_server_to_group(const std::string& group);

  // Code shared by several instances: owned by root, readable by everyone, writable by no one (but root).
  bool publish_shared_source(const std::filesystem::path&);

  bool restrict_directory(const std::filesystem::path&);

  // Moves an instance that was created with the web server's group to its own group. Can be run again on an instance that already is isolated.
  bool isolate_instance(InstanceEnvironment&);
}
