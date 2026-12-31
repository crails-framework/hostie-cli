#include "../environment.hpp"
#include "../httpd.hpp"

using namespace std;
using namespace HttpServer;

// The Keycloak server installed by `wizard keycloak`, behind nginx
namespace Keycloak
{
  void site_initializer(const InstanceEnvironment& environment, Site& site)
  {
    const string target = "keycloak-server";

    site.upstreams.push_back(Upstream{
      target, "127.0.0.1", static_cast<unsigned short>(stoi(environment.get_variable("APPLICATION_PORT")))
    });
    site.locations.push_back(Location{
      "/", target, AppProxyLocation, SslRequired,
      { // its cookies and tokens make large headers
        "proxy_buffer_size 128k;",
        "proxy_buffers 4 256k;",
        "proxy_busy_buffers_size 256k;"
      }
    });
  }
}
