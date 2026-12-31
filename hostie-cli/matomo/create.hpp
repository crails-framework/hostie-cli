#pragma once
#include "../phpfpm_creator.hpp"

struct InstanceUser;
class MysqlDatabase;

namespace Matomo
{
  class CreateCommand : public PhpFpmCreator
  {
  public:
    std::string_view description() const override
    {
      return "creates a new matomo instance with its own system user and database";
    }

    void options_description(boost::program_options::options_description& options) const override;
    int run() override;
    void append_custom_fpm_pool_settings(std::ostream&) override;

  private:
    bool copy_source(const InstanceUser&, const std::filesystem::path& source);
    bool write_configuration(const InstanceUser&, const MysqlDatabase&);
    bool install(const std::string& password);
    int cancel(InstanceUser&, MysqlDatabase&);
  };
}
