#include <boost/program_options.hpp>
#include <crails/read_file.hpp>
#include <filesystem>
#include <iostream>
#include <crails/cli/command_index.hpp>
#include <crails/cli/process.hpp>
#include <crails/cli/with_path.hpp>
#include "crailscms/index.hpp"
#include "wordpress/index.hpp"
#include "odoo/index.hpp"
#include "nextcloud/index.hpp"
#include "html/index.hpp"
#include "webapp/index.hpp"
#include "matomo/index.hpp"
#include "wizards/index.hpp"
#include "nginx/index.hpp"
#include "admin.hpp"
#include "isolate_command.hpp"
#include "hostie_variables.hpp"
#include <crails/logger.hpp>
#include "keycloak/instance.hpp"
#include "quota/command.hpp"

using namespace std;

bool sudo = false;

int main(int argc, const char** argv)
{
  // the HTTP client logs whole requests and answers, secrets included, at debug level
  Crails::logger.set_log_level(Crails::Logger::Info);
  HostieVariables::global = make_unique<HostieVariables>();
  Crails::CommandIndex index;
  Crails::WithPath path_lock(HostieVariables::global->variable_or("hostie-root-path", "/var/lib/hosties"));

  index.add_command("crailscms", []() { return std::make_shared<CrailsCmsIndex>(); });
  index.add_command("wordpress", []() { return std::make_shared<WordpressIndex>(); });
  index.add_command("odoo",      []() { return std::make_shared<OdooIndex>(); });
  index.add_command("nextcloud", []() { return std::make_shared<NextCloudIndex>(); });
  index.add_command("keycloak",  []() { return std::make_shared<KeycloakIndex>(); });
  index.add_command("quota",     []() { return std::make_shared<QuotaIndex>(); });
  index.add_command("matomo",    []() { return std::make_shared<MatomoIndex>(); });
  index.add_command("html",      []() { return std::make_shared<HtmlIndex>(); });
  index.add_command("webapp",    []() { return std::make_shared<WebAppIndex>(); });
  index.add_command("nginx",     []() { return std::make_shared<Nginx::IndexCommand>(); }); // TODO check for nginx first ?
  index.add_command("wizard",    []() { return std::make_shared<WizardsIndex>(); });
  index.add_command("isolate",   []() { return std::make_shared<IsolateCommand>(); });
  index.add_command("admin",     []() { return std::make_shared<AdminIndex>(); });
  if (index.initialize(argc, argv))
    return index.run();
  return -1;
}
