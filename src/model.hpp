#pragma once
#include <map>
#include <string>
#include <vector>

namespace dh
{
struct EngineResource
{
    std::string provider;
    std::string project;
};

struct Definition
{
    EngineResource engine;
    std::map<std::string, std::vector<std::string>> pipelines;
};
} // namespace dh
