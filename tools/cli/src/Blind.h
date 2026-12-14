#pragma once

// Blind, loudness-matched ABX tests (issue #27, docs/listening.md). Run offline on any two
// renders of the same material: two builds, Cirrus against another chain, or a realtime
// recording against an offline bounce.

#include "Commands.h"

#include <string>
#include <vector>

namespace cirrus::cli
{
/** cirrus-cli blind make <a.wav> <b.wav> <dir> [--trials N] [--start S] [--seconds S] [--seed N] */
int blindMake (const Args& args);

/** cirrus-cli blind score <dir>/key.json <answers.txt> [--json] */
int blindScore (const Args& args);

/** Chance of k or more right out of n by guessing: the one-sided binomial p-value at 1/2. */
double abxPValue (int correct, int trials);

/** Reads an answers file: lines "X01: A" (case and spaces do not matter, "#" starts a comment).
    Throws std::invalid_argument for a trial with no answer or one that is not A or B. */
std::vector<char> readAnswers (const std::string& text, int trials);
} // namespace cirrus::cli
