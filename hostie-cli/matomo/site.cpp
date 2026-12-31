#include "../environment.hpp"
#include "../httpd.hpp"

using namespace std;
using namespace HttpServer;

namespace Matomo
{
  void site_initializer(const InstanceEnvironment& environment, Site& site)
  {
    site.custom_settings = {
      "index index.php;",
      "server_tokens off;",
      "add_header Referrer-Policy origin always;",
      "add_header X-Content-Type-Options nosniff always;"
    };

    // Only the entry points of Matomo run PHP: nothing else it holds does
    site.locations.push_back(Location{
      "~ ^/(index|matomo|piwik|js/index|plugins/HeatmapSessionRecording/configs)\\.php$", {}, CustomLocation, SslOnly,
      {
        "try_files $fastcgi_script_name =404;",
        "include fastcgi.conf;",
        "fastcgi_param HTTP_PROXY \"\";",
        "fastcgi_pass unix:" + environment.get_variable("PHP_FPM_SOCKET") + ';'
      }
    });
    site.locations.push_back(Location{
      "~ \\.php(?:$|/)", {}, CustomLocation, SslOnly, {"deny all;"}
    });
    site.locations.push_back(Location{
      "~ ^/(?:config|tmp|core|lang|misc/user/.*\\.(?!png$|jpg$|jpeg$|gif$|svg$))(?:/|$)", {}, CustomLocation, SslOnly,
      {"deny all;"}
    });
    // command line tools and project files of the release
    site.locations.push_back(Location{
      "~ ^/(?:console|composer\\.(?:json|lock)|.*\\.(?:md|sh|sql|twig|lock))$", {}, CustomLocation, SslOnly, {"deny all;"}
    });
    site.locations.push_back(Location{
      "~ /\\.(?!well-known)", {}, CustomLocation, SslOnly, {"deny all;"}
    });
    site.locations.push_back(Location{
      "/", {}, CustomLocation, SslRequired, {"try_files $uri $uri/ =404;"}
    });
  }
}
