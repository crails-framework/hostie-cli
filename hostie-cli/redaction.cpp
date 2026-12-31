#include "redaction.hpp"
#include <regex>

using namespace std;

string redact_secrets(string_view text)
{
  static const regex url_password(R"((://[^:/@\s"']*:)[^\s"'/]+@)");
  static const regex quoted_secret(R"((IDENTIFIED BY |PASSWORD |password=|--database-pass |--admin-pass )'(?:[^'\\]|\\.)*')", regex::icase);
  string result(text);

  result = regex_replace(result, url_password, "$1***@");
  return regex_replace(result, quoted_secret, "$1'***'");
}
