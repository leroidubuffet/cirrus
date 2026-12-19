#pragma once

// The core modules cirrus-cli can run (render, aliasing).

#include "WavFile.h"

#include <functional>
#include <map>
#include <string>

namespace cirrus::cli
{
/** A core module that render can run: process one block in place, report latency. */
struct Module
{
    std::string description;
    std::function<int (const Audio&, int blockSize)> prepare;  // returns latency in samples
    std::function<void (float* const*, int numChannels, int numSamples)> process;
};

/** Every module, by name. Each call makes fresh instances. */
std::map<std::string, Module> makeModules();

/** Runs a module over the whole file in blocks and removes its latency, so output aligns with input. */
Audio runModule (Module& module, const Audio& in, int blockSize);
} // namespace cirrus::cli
