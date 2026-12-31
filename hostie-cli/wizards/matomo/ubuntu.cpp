#include "ubuntu.hpp"
#include "source.hpp"
#include "../mysql/ubuntu.hpp"
#include <iostream>

using namespace std;
using namespace MatomoWizard;

int Ubuntu::run()
{
  requirements = {
    "php", "php-fpm", "php-mysql", "php-curl", "php-gd", "php-mbstring", "php-xml",
    "cron",           // report archiving and backups
    "curl", "gnupg", "tar", "sudo"
  };
  if (!require_wizard<UbuntuMysqlWizard>() || !install_requirements())
  {
    cerr << "failed to install required packages" << endl;
    return -1;
  }
  return install_source() ? 0 : -1;
}
