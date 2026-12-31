#include "httpd.hpp"

using namespace std;
using namespace HttpServer;

namespace Wordpress
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

namespace CrailsCMS
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

namespace Odoo
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

namespace NextCloud
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

namespace Matomo
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

namespace Keycloak
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

namespace Html
{
  void site_initializer(const InstanceEnvironment&, Site&);
}

const map<string, SiteInitializer> Site::initializers{
  {"Wordpress", &Wordpress::site_initializer},
  {"CrailsCMS", &CrailsCMS::site_initializer},
  {"Odoo",      &Odoo::site_initializer},
  {"NextCloud", &NextCloud::site_initializer},
  {"HTML",      &Html::site_initializer},
  {"Keycloak",  &Keycloak::site_initializer},
  {"Matomo",    &Matomo::site_initializer}
};
