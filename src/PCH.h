#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// Windows.h (pulled in by spdlog) #defines GetObject -> GetObjectA/W, which breaks calls to RE methods with that name.
#ifdef GetObject
#	undef GetObject
#endif

namespace logger = SKSE::log;
using namespace std::literals;
