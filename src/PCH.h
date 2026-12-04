#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <atomic>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// Windows.h (pulled in by spdlog) #defines some names that clash with CommonLib functions
// (GetObject -> GetObjectA, PlaySound -> PlaySoundA). Remove those macros.
#ifdef GetObject
#	undef GetObject
#endif
#ifdef PlaySound
#	undef PlaySound
#endif

namespace logger = SKSE::log;
using namespace std::literals;
