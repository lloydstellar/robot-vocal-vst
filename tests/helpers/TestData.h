#pragma once

#include "text/Lyrics.h"

#include <memory>
#include <string>

/** The real lexicon asset, read from the source tree as the plugin reads it from its BinaryData. */
namespace testData
{
    inline std::string asset (const std::string& path) { return std::string (RV_ASSETS_DIR) + "/" + path; }

    inline std::shared_ptr<const rv::Lexicon> lexicon()
    {
        static const auto lex = rv::Lexicon::fromFile (asset ("lexicon/cmudict.bin").c_str());
        return lex;
    }

    inline const rv::Lyrics& lyrics()
    {
        static const rv::Lyrics l (lexicon());
        return l;
    }
}
