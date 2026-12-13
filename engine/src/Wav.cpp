// FCP CORISTA - WAV multicanale (vedi Wav.h)
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only (vedi LICENSE.txt e NOTICE.txt)
#include "corista/Wav.h"
#include "corista/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <random>

namespace corista {

static uint32_t rd32(const unsigned char* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
static uint16_t rd16(const unsigned char* p) { return uint16_t(p[0] | p[1] << 8); }

bool readWav(const std::string& path, WavData& out, std::string& err) {
    std::ifstream f(platform::fsPath(path), std::ios::binary);
    if (!f) { err = "impossibile aprire " + path; return false; }
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) {
        err = "non e' un file WAV"; return false;
    }
    int fmt = 0, nch = 0, bits = 0;
    uint32_t rate = 0, mask = 0;
    const unsigned char* data = nullptr;
    size_t dataLen = 0;
    for (size_t pos = 12; pos + 8 <= d.size();) {
        const uint32_t len = rd32(&d[pos + 4]);
        const unsigned char* c = &d[pos + 8];
        const size_t avail = std::min<size_t>(len, d.size() - pos - 8);
        if (!std::memcmp(&d[pos], "fmt ", 4) && avail >= 16) {
            fmt = rd16(c); nch = rd16(c + 2); rate = rd32(c + 4); bits = rd16(c + 14);
            if (fmt == 0xFFFE && avail >= 40) { mask = rd32(c + 20); fmt = rd16(c + 24); }
        } else if (!std::memcmp(&d[pos], "data", 4)) {
            data = c; dataLen = avail;
        }
        pos += 8 + len + (len & 1);
    }
    if (!data || nch <= 0 || rate == 0) { err = "WAV senza formato o dati"; return false; }
    const bool isF = fmt == 3;
    if (!(fmt == 1 || isF) || !(bits == 16 || bits == 24 || bits == 32 || (isF && bits == 64))) {
        err = "formato WAV non gestito (PCM 16/24/32 o float 32/64)"; return false;
    }
    const int bps = bits / 8;
    const size_t frames = dataLen / size_t(bps * nch);
    out.sampleRate = rate; out.mask = mask; out.bits = bits; out.isFloat = isF;
    out.ch.assign(size_t(nch), std::vector<float>(frames));
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < nch; ++c) {
            const unsigned char* p = data + (i * size_t(nch) + size_t(c)) * size_t(bps);
            double v = 0;
            if (isF && bits == 32) { float x; std::memcpy(&x, p, 4); v = x; }
            else if (isF) { double x; std::memcpy(&x, p, 8); v = x; }
            else if (bits == 16) v = int16_t(rd16(p)) / 32768.0;
            else if (bits == 24) v = double(int32_t(uint32_t(p[0]) << 8 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 24) >> 8) / 8388608.0;
            else v = int32_t(rd32(p)) / 2147483648.0;
            out.ch[size_t(c)][i] = float(v);
        }
    return true;
}

static void put32(std::vector<unsigned char>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((v >> (8 * i)) & 255); }
static void put16(std::vector<unsigned char>& b, uint16_t v) { b.push_back(v & 255); b.push_back(v >> 8); }

bool writeWav(const std::string& path, const WavData& in, int bits, std::string& err) {
    const int nch = int(in.ch.size());
    if (nch == 0) { err = "nessun canale"; return false; }
    if (bits != 16 && bits != 24 && bits != 32) { err = "profondita' 16, 24 o 32 (float)"; return false; }
    const bool isF = bits == 32, ext = nch > 2;
    uint32_t mask = in.mask;
    if (ext && !mask) {
        switch (nch) {
            case 4: mask = 0x33; break;
            case 6: mask = 0x3F; break;
            case 8: mask = 0x63F; break;
            case 12: mask = 0x2D63F; break;
            default: mask = 0;
        }
    }
    const size_t frames = in.frames(), bps = size_t(bits / 8);
    const size_t dataLen = frames * size_t(nch) * bps;
    std::vector<unsigned char> b;
    b.reserve(dataLen + 80);
    b.insert(b.end(), {'R', 'I', 'F', 'F'});
    put32(b, uint32_t(4 + 8 + (ext ? 40 : 16) + 8 + dataLen));
    b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(b, ext ? 40 : 16);
    put16(b, ext ? 0xFFFE : (isF ? 3 : 1));
    put16(b, uint16_t(nch));
    put32(b, uint32_t(in.sampleRate));
    put32(b, uint32_t(in.sampleRate * nch * double(bps)));
    put16(b, uint16_t(nch * int(bps)));
    put16(b, uint16_t(bits));
    if (ext) {
        put16(b, 22); put16(b, uint16_t(bits)); put32(b, mask);
        // sottoformato: PCM {00000001-0000-0010-8000-00aa00389b71} o float (00000003-...)
        put32(b, isF ? 3 : 1); put16(b, 0); put16(b, 0x10);
        b.insert(b.end(), {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71});
    }
    b.insert(b.end(), {'d', 'a', 't', 'a'});
    put32(b, uint32_t(dataLen));
    std::mt19937 rng(12345);
    std::uniform_real_distribution<double> u(-0.5, 0.5);
    const double scale = bits == 16 ? 32767.0 : 8388607.0;
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < nch; ++c) {
            const double v = in.ch[size_t(c)][i];
            if (isF) { float x = float(v); unsigned char t[4]; std::memcpy(t, &x, 4); b.insert(b.end(), t, t + 4); continue; }
            const double q = std::round(v * scale + u(rng) + u(rng));  // dither TPDF
            const long long s = std::max<long long>(-(long long)scale - 1, std::min<long long>((long long)scale, (long long)q));
            for (size_t k = 0; k < bps; ++k) b.push_back((unsigned long long)s >> (8 * k) & 255);
        }
    std::ofstream f(platform::fsPath(path), std::ios::binary);
    if (!f) { err = "impossibile scrivere " + path; return false; }
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    return bool(f);
}

}  // namespace corista
