#include "integration.hpp"
#include "../environment.hpp"
#include "../hostie_variables.hpp"
#include <iostream>

using namespace std;

bool Keycloak::configured()
{
  return HostieVariables::global->has_variable("keycloak-url")
     && !HostieVariables::global->variable("keycloak-url").empty();
}

Crails::Keycloak::Admin Keycloak::connect()
{
  return Crails::Keycloak::Admin(
    Crails::Keycloak::Server::from_url(HostieVariables::global->variable("keycloak-url"))
  );
}

Crails::Keycloak::Application Keycloak::register_instance(
  Crails::Keycloak::Admin& admin, InstanceEnvironment& environment,
  const vector<string>& domains, const vector<string>& redirect_paths)
{
  const string recorded = environment.get_variable("KEYCLOAK_CLIENT_ID");
  Crails::Keycloak::ApplicationSpec spec;

  // the identifier does not change once set, so that granted access is kept
  spec.client_id = recorded.empty() ? domains.front() : recorded;
  spec.name      = environment.get_project_name();
  for (const string& domain : domains)
  {
    for (const string& path : redirect_paths)
      spec.redirect_uris.push_back("https://" + domain + path);
    spec.post_logout_redirect_uris.push_back("https://" + domain + "/*");
  }
  const Crails::Keycloak::Application application = admin.ensure_application(spec);

  environment.set_variable("KEYCLOAK_CLIENT_ID", application.client_id);
  if (!environment.save())
    throw runtime_error("could not write " + environment.get_path().string());
  return application;
}

void Keycloak::forget_instance(const InstanceEnvironment& environment)
{
  const string client_id = environment.get_variable("KEYCLOAK_CLIENT_ID");

  if (client_id.empty() || !configured())
    return ;
  try
  {
    cerr << "removing keycloak client " << client_id << endl;
    connect().remove_application(client_id);
  }
  catch (const exception& error)
  {
    // the instance is removed anyway
    cerr << "warning: " << error.what() << endl;
  }
}
