#pragma once
#include <filesystem>
#include <string>

class InstanceEnvironment;

std::string php_version();
std::filesystem::path fpm_pool_path(const InstanceEnvironment&);
std::string php_string(const std::string& value); // `value` as a PHP string literal
bool run_php_script(const std::string& user, const std::filesystem::path& directory, const std::string& script);
