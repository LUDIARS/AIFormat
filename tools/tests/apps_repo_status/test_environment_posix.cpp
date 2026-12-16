#include "test_environment.h"

#include <stdlib.h>

namespace aiformat::repo_status::testing {

bool set_environment_variable(const std::string& name, const std::string& value) {
    return ::setenv(name.c_str(), value.c_str(), 1) == 0;
}

bool unset_environment_variable(const std::string& name) { return ::unsetenv(name.c_str()) == 0; }

} // namespace aiformat::repo_status::testing
