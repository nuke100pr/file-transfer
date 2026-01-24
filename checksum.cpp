#include "checksum.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace {
// SHA-256, FIPS 180-4 sections 4.1.2, 4.2.2, 5 and 6.2.
constexpr uint32_t k[] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

uint32_t rotate(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32 - n));
}

class Sha256 {
    uint32_t state[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                         0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint8_t block[64]{};
    size_t used = 0;
    uint64_t total = 0;

    void compress() {
        uint32_t w[64]{};
        for (int i = 0; i < 64; ++i)
            w[i/4] = (w[i/4] << 8) | block[i];
        for (int i = 16; i < 64; ++i) {
            uint32_t x = w[i-15], y = w[i-2];
            uint32_t s0 = rotate(x,7) ^ rotate(x,18) ^ (x >> 3);
            uint32_t s1 = rotate(y,17) ^ rotate(y,19) ^ (y >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        auto [a,b,c,d,e,f,g,h] = state;
        for (int i = 0; i < 64; ++i) {
            uint32_t sum1 = rotate(e,6) ^ rotate(e,11) ^ rotate(e,25);
            uint32_t choice = (e & f) ^ (~e & g);
            uint32_t t1 = h + sum1 + choice + k[i] + w[i];
            uint32_t sum0 = rotate(a,2) ^ rotate(a,13) ^ rotate(a,22);
            uint32_t majority = (a & b) ^ (b & c) ^ (a & c);
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + sum0 + majority;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }
public:
    void update(const uint8_t* data, size_t size) {
        total += size;
        while (size) {
            size_t n = std::min(size, sizeof block - used);
            std::memcpy(block + used, data, n);
            data += n;
            size -= n;
            used += n;
            if (used == sizeof block) {
                compress();
                used = 0;
            }
        }
    }

    Digest finish() {
        // Padding ends with the original length in bits, big endian.
        uint64_t bits = total * 8;
        uint8_t padding[64]{0x80};
        update(padding, used < 56 ? 56 - used : 120 - used);
        uint8_t length[8];
        for (int i = 0; i < 8; ++i) length[i] = uint8_t(bits >> (56 - 8*i));
        update(length, 8);
        Digest result{};
        for (int i = 0; i < 32; ++i)
            result[i] = uint8_t(state[i/4] >> (24 - 8*(i%4)));
        return result;
    }
};
}

Digest hashFile(FILE* file, const std::function<void()>& tick) {
    Sha256 hash;
    uint8_t buffer[64 * 1024];
    while (size_t count = std::fread(buffer, 1, sizeof buffer, file)) {
        hash.update(buffer, count);
        if (tick) tick();
    }
    if (std::ferror(file)) throw std::runtime_error("Read failed. Check disk and file permissions.");
    return hash.finish();
}

Digest hashText(const std::string& text) {
    Sha256 hash;
    hash.update(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    return hash.finish();
}

std::string hexDigest(const Digest& digest) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (auto byte : digest) {
        result += digits[byte >> 4];
        result += digits[byte & 15];
    }
    return result;
}
