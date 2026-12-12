#include "DeliveryReport.h"

#include "WavFile.h"

#include <cirrus/delivery/Report.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    void writeFile (const std::string& path, const std::string& text)
    {
        std::ofstream f (path, std::ios::binary);
        if (! f)
            throw std::runtime_error ("cannot write " + path);
        f << text;
    }

    std::vector<const delivery::Target*> chosenTargets (const Args& args)
    {
        std::vector<const delivery::Target*> chosen;
        if (! args.flag ("target"))
        {
            // Without --target, every target that fits the file: Atmos only for immersive renders.
            for (const auto& t : delivery::targets())
                chosen.push_back (&t);
            return chosen;
        }
        std::stringstream ss (args.get ("target", ""));
        std::string id;
        while (std::getline (ss, id, ','))
        {
            const auto* t = delivery::findTarget (id);
            if (t == nullptr)
            {
                std::string known;
                for (const auto& k : delivery::targets())
                    known += (known.empty() ? "" : ", ") + k.id;
                throw std::invalid_argument ("unknown target '" + id + "'; known targets: " + known);
            }
            chosen.push_back (t);
        }
        return chosen;
    }
} // namespace

int deliveryReport (const Args& args)
{
    if (args.positional.size() != 1)
        throw std::invalid_argument ("usage: deliver <master.wav> [--target spotify,apple-music,apple-atmos] [--weights w1,w2,...] "
                                     "[--no-codecs] [--json] [--json-out F] [--markdown-out F]");
    const auto& path = args.positional[0];
    auto audio = readWav (path);

    delivery::Master m;
    m.name = std::filesystem::path (path).filename().string();
    m.sampleRate = audio.sampleRate;
    m.bitsPerSample = audio.bitsPerSample;
    m.isFloat = audio.isFloat;
    m.channels = std::move (audio.channels);
    if (args.flag ("weights"))
    {
        std::stringstream ss (args.get ("weights", ""));
        std::string item;
        while (std::getline (ss, item, ','))
            m.channelWeights.push_back (std::stod (item));
    }

    auto targets = chosenTargets (args);
    if (! args.flag ("target"))
        std::erase_if (targets, [&] (const delivery::Target* t) { return t->minChannels && (int) m.channels.size() < *t->minChannels; });

    delivery::Options options;
    options.runCodecs = ! args.flag ("no-codecs");
    const auto report = delivery::analyse (m, targets, options);

    if (args.flag ("json-out"))
        writeFile (args.get ("json-out", ""), delivery::toJson (report));
    if (args.flag ("markdown-out"))
        writeFile (args.get ("markdown-out", ""), delivery::toMarkdown (report));
    std::fputs ((args.flag ("json") ? delivery::toJson (report) : delivery::toText (report)).c_str(), stdout);
    return report.passed() ? exitOk : exitMismatch;
}
} // namespace cirrus::cli
