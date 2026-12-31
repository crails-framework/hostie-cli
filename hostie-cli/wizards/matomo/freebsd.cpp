#include "freebsd.hpp"
#include "source.hpp"
#include "../mysql/freebsd.hpp"
#include <crails/cli/process.hpp>
#include <iostream>
#define PHP_PREFIX FREEBSD_PHP_PREFIX

using namespace std;
using namespace MatomoWizard;

int FreeBSD::run()
{
  requirements = {
    PHP_PREFIX,
    PHP_PREFIX "-ctype", PHP_PREFIX "-curl", PHP_PREFIX "-dom", PHP_PREFIX "-fileinfo",
    PHP_PREFIX "-filter", PHP_PREFIX "-gd", PHP_PREFIX "-iconv", PHP_PREFIX "-intl",
    PHP_PREFIX "-mbstring", PHP_PREFIX "-mysqli", PHP_PREFIX "-pdo_mysql", PHP_PREFIX "-posix",
    PHP_PREFIX "-session", PHP_PREFIX "-simplexml", PHP_PREFIX "-tokenizer", PHP_PREFIX "-xml",
    PHP_PREFIX "-zlib",
    "curl", "gnupg", "sudo"
  };
  if (!require_wizard<FreeBSDMysqlWizard>() || !install_requirements())
  {
    cerr << "failed to install required packages" << endl;
    return -1;
  }
  if (!install_source())
    return -1;
  Crails::run_command("service php_fpm onestart") && Crails::run_command("sysrc php_fpm_enable=\"YES\"");
  return 0;
}
