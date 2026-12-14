#pragma once

#include <map>
#include <string>
#include <vector>

namespace cirrus::cli
{
/** Exit codes: 0 success (or comparison passed), 1 comparison failed, 2 usage or I/O error. */
enum ExitCode
{
    exitOk = 0,
    exitMismatch = 1,
    exitError = 2
};

/** Positional arguments plus --key value options and --flags. */
struct Args
{
    std::vector<std::string> positional;
    std::map<std::string, std::string> options;

    bool flag (const std::string& name) const { return options.count (name) > 0; }
    std::string get (const std::string& name, const std::string& fallback) const;
    double number (const std::string& name, double fallback) const;
};

/** Parses argv after the command name. */
Args parseArgs (const std::vector<std::string>& argv);

int render (const Args& args);
int measure (const Args& args);
int compare (const Args& args);
int generate (const Args& args);
int modules (const Args& args);
int version (const Args& args);
} // namespace cirrus::cli
