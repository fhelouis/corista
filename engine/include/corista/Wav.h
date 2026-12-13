// FCP CORISTA - WAV multicanale (lettura PCM 16/24/32 e float 32/64, anche EXTENSIBLE; scrittura 16/24 con dither TPDF
// o 32 float, EXTENSIBLE con la maschera standard oltre i 2 canali).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only (vedi LICENSE.txt e NOTICE.txt)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace corista {

struct WavData {
    double sampleRate = 48000;
    std::vector<std::vector<float>> ch;  // un vettore per canale
    uint32_t mask = 0;
    int bits = 24;
    bool isFloat = false;
    size_t frames() const { return ch.empty() ? 0 : ch[0].size(); }
};

bool readWav(const std::string& path, WavData& out, std::string& err);
bool writeWav(const std::string& path, const WavData& in, int bits, std::string& err);  // bits 16, 24 o 32 (float)

}  // namespace corista
