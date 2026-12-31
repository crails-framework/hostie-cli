#include "users_command.hpp"
#include "maintenance.hpp"
#include "../php.hpp"
#include <iostream>
#include <sstream>

using namespace std;
using namespace Matomo;

void UserCommand::options_description(boost::program_options::options_description& options) const
{
  InstanceCommand::options_description(options);
  options.add_options()
    ("login", boost::program_options::value<string>(), "login of the user (name@domain with keycloak)")
    ("email", boost::program_options::value<string>(), "email address (defaults to the login)")
    ("site", boost::program_options::value<vector<string>>()->multitoken(), "urls of the websites the user gets access to")
    ("access", boost::program_options::value<string>(), "view (default), write or admin")
    ("superuser", "full rights over matomo")
    ("revoke", "take access away from the user (from --site only, if given)");
}

int UserCommand::run()
{
  if (!options.count("login"))
  {
    cerr << "missing required option --login" << endl;
    return -1;
  }

  const string login = options["login"].as<string>();
  const string email = options.count("email") ? options["email"].as<string>() : login;
  const string access = options.count("access") ? options["access"].as<string>() : "view";
  ostringstream script;

  if (access != "view" && access != "write" && access != "admin")
  {
    cerr << "unknown access level " << access << endl;
    return -1;
  }
  script
    << "$login = " << php_string(login) << ";\n"
    << "$users = \\Piwik\\Plugins\\UsersManager\\API::getInstance();\n"
    << "$model = new \\Piwik\\Plugins\\UsersManager\\Model();\n"
    << "$sites = \\Piwik\\Plugins\\SitesManager\\API::getInstance();\n";
  if (options.count("revoke"))
  {
    script
      << "if (!$model->getUser($login)) return;\n";
    if (options.count("site"))
    {
      script << "$ids = [];\n";
      for (const string& url : options["site"].as<vector<string>>())
      {
        script
          << "foreach ($sites->getSitesIdFromSiteUrl(" << php_string(url) << ") as $site)\n"
          << "  $ids[] = $site['idsite'];\n";
      }
      script << "if ($ids) $users->setUserAccess($login, 'noaccess', $ids);\n";
    }
    else
    {
      script
        << "$model->setSuperUserAccess($login, false);\n"
        << "$users->setUserAccess($login, 'noaccess', $sites->getAllSitesId());\n";
    }
  }
  else
  {
    // the password is never used with keycloak, and can be reset without it
    script
      << "if (!$model->getUser($login))\n"
      << "  $users->addUser($login, bin2hex(random_bytes(24)), " << php_string(email) << ");\n"
      << "$ids = [];\n";
    if (options.count("site"))
    {
      for (const string& url : options["site"].as<vector<string>>())
      {
        script
          << "$found = $sites->getSitesIdFromSiteUrl(" << php_string(url) << ");\n"
          << "if (!$found) throw new Exception('unknown website: ' . " << php_string(url) << ");\n"
          << "foreach ($found as $site) $ids[] = $site['idsite'];\n";
      }
    }
    script << "if ($ids) $users->setUserAccess($login, " << php_string(access) << ", $ids);\n";
    if (options.count("superuser"))
      script << "$model->setSuperUserAccess($login, true);\n";
  }
  return run_in_matomo(environment, script.str()) ? 0 : 2;
}

void WebsiteCommand::options_description(boost::program_options::options_description& options) const
{
  InstanceCommand::options_description(options);
  options.add_options()
    ("url", boost::program_options::value<string>(), "address of a website to add")
    ("title", boost::program_options::value<string>(), "its name in matomo (defaults to the url)");
}

int WebsiteCommand::run()
{
  ostringstream script;

  script << "$sites = \\Piwik\\Plugins\\SitesManager\\API::getInstance();\n";
  if (options.count("url"))
  {
    const string url = options["url"].as<string>();
    const string title = options.count("title") ? options["title"].as<string>() : url;

    script
      << "if (!$sites->getSitesIdFromSiteUrl(" << php_string(url) << "))\n"
      << "  $sites->addSite(" << php_string(title) << ", " << php_string(url) << ");\n";
  }
  script
    << "foreach ($sites->getAllSites() as $site)\n"
    << "  echo $site['idsite'], \"\\t\", $site['main_url'], \"\\t\", $site['name'], \"\\n\";\n";
  return run_in_matomo(environment, script.str()) ? 0 : 2;
}
