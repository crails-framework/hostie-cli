#pragma once
#include <filesystem>
#include <string>

// What installing Keycloak involves on every platform. Settings are read from
// the environment, or from the hostie rc file:
//
//   KEYCLOAK_HOSTNAME   keycloak-hostname   public domain name (required)
//   KEYCLOAK_REALM      keycloak-realm      realm holding the accounts (cloud)
//   KEYCLOAK_HTTP_PORT  keycloak-http-port  port on the loopback interface (8180)
//   KEYCLOAK_SMTP       smtp://<user>:<password>@<host>:<port>, for invitations
//   KEYCLOAK_MAIL_FROM  sender of these emails
namespace KeycloakWizard
{
  struct Setup
  {
    std::filesystem::path home; // where the distribution is
    std::string hostname;
    std::string realm;
    std::string mail_server, mail_from;
    unsigned short port = 8180;

    bool load();
    bool prepare_user() const;
    // creates the database, and writes conf/keycloak.conf
    bool configure();
    // a temporary administrator, usable once the server is started
    bool create_bootstrap_account();
    // once the server runs: the realm, the account hostie-cli uses, the site
    bool configure_realm() const;

    std::string bootstrap_client, bootstrap_secret;
    std::string database_url;
  };
}
