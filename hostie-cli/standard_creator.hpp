#pragma once
#include "./instance_command.hpp"
#include "./hostie_variables.hpp"
#include <filesystem>

class SystemService;
struct InstanceUser;

class StandardCreator : public InstanceCommand
{
protected:
  std::filesystem::path var_directory;
  int state = 0;
public:
  enum StateFlag
  {
    VarDirectoryCreated = 1,
    DatabaseCreated = 2,
    UserCreated = 4,
    LogDirectoryCreated = 8,
  };

  enum OptionFlags
  {
    WithoutPort = 1,
    WithoutGroup = 2
  };

  virtual bool initialize(int argc, const char** argv) override;
  virtual void options_description(boost::program_options::options_description& options) const override;
  void custom_options_description(boost::program_options::options_description& options, int flags = 0) const;

  virtual bool prepare_environment_file();
  virtual bool prepare_runtime_directory(const InstanceUser&);
  virtual bool web_server_reads_files() const { return false; }
  virtual bool prepare_log_directory(const SystemService&);
  virtual std::filesystem::path get_log_directory() const;
  virtual bool create_user(InstanceUser& user);
  static  bool load_user(InstanceUser& user, const boost::program_options::variables_map& options);

  std::string default_admin_login() const;
  std::string default_admin_password() const;

  virtual int cancel(InstanceUser&);
};
