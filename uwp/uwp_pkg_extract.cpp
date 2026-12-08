#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "uwp_pkg_extract.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <system_error>
#include <utility>

#ifdef PT_XBOX_UWP
#include "uwp_platform.h"
#endif

namespace pt::uwp {

namespace {

uint16_t ReadLE16(const uint8_t* p) {
    return static_cast<uint16_t>(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
}
uint32_t ReadLE32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
uint64_t ReadLE64(const uint8_t* p) {
    return uint64_t(ReadLE32(p)) | (uint64_t(ReadLE32(p + 4)) << 32);
}
uint32_t ReadBE32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
uint64_t ReadBE64(const uint8_t* p) {
    return (uint64_t(ReadBE32(p)) << 32) | uint64_t(ReadBE32(p + 4));
}
void WriteBE32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}
void WriteLE32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
    p[2] = static_cast<uint8_t>(v >> 16);
    p[3] = static_cast<uint8_t>(v >> 24);
}
void WriteLE64(uint8_t* p, uint64_t v) {
    WriteLE32(p, static_cast<uint32_t>(v));
    WriteLE32(p + 4, static_cast<uint32_t>(v >> 32));
}

int Seek64(std::FILE* f, uint64_t offset) {
#ifdef _WIN32
    return _fseeki64(f, static_cast<__int64>(offset), SEEK_SET);
#else
    return fseeko(f, static_cast<off_t>(offset), SEEK_SET);
#endif
}

std::FILE* DefaultOpenFile(const std::filesystem::path& path, const char* mode) {
#ifdef PT_XBOX_UWP
    return OpenFileFromApp(path, mode);
#elif defined(_WIN32)
    std::wstring wmode;
    for (const char* p = mode; p && *p; ++p) wmode.push_back(static_cast<wchar_t>(*p));
    std::FILE* f = nullptr;
    _wfopen_s(&f, path.c_str(), wmode.c_str());
    return f;
#else
    return std::fopen(path.c_str(), mode);
#endif
}

bool DefaultCreateDirs(const std::filesystem::path& path) {
#ifdef PT_XBOX_UWP
    return CreateDirectoriesFromApp(path);
#else
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return !ec || std::filesystem::is_directory(path, ec);
#endif
}

// ============================================================================
// RSA-2048 Keysets (Maxton/LibOrbisPkg reference constants, big-endian)
// ============================================================================

constexpr uint8_t kPkgDerivedKey3Modulus[256] = {
    0xD2, 0x12, 0xFC, 0x33, 0x5F, 0x6D, 0xDB, 0x83, 0x16, 0x09, 0x62, 0x8B, 0x03, 0x56, 0x27, 0x37,
    0x82, 0xD4, 0x77, 0x85, 0x35, 0x29, 0x39, 0x2D, 0x52, 0x6B, 0x8C, 0x4C, 0x8C, 0xFB, 0x06, 0xC1,
    0x84, 0x5B, 0xE7, 0xD4, 0xF7, 0xBC, 0xD2, 0x4E, 0x62, 0x45, 0xCD, 0x2A, 0xBB, 0xD7, 0x77, 0x76,
    0x45, 0x36, 0x55, 0x27, 0x3F, 0xB3, 0xF5, 0xF9, 0x8E, 0xDA, 0x4B, 0xEF, 0xAA, 0x59, 0xAE, 0xB3,
    0x9B, 0xEA, 0x54, 0x98, 0xD2, 0x06, 0x32, 0x6A, 0x58, 0x31, 0x2A, 0xE0, 0xD4, 0x4F, 0x90, 0xB5,
    0x0A, 0x7D, 0xEC, 0xF4, 0x3A, 0x9C, 0x52, 0x67, 0x2D, 0x99, 0x31, 0x8E, 0x0C, 0x43, 0xE6, 0x82,
    0xFE, 0x07, 0x46, 0xE1, 0x2E, 0x50, 0xD4, 0x1F, 0x2D, 0x2F, 0x7E, 0xD9, 0x08, 0xBA, 0x06, 0xB3,
    0xBF, 0x2E, 0x20, 0x3F, 0x4E, 0x3F, 0xFE, 0x44, 0xFF, 0xAA, 0x50, 0x43, 0x57, 0x91, 0x69, 0x94,
    0x49, 0x15, 0x82, 0x82, 0xE4, 0x0F, 0x4C, 0x8D, 0x9D, 0x2C, 0xC9, 0x5B, 0x1D, 0x64, 0xBF, 0x88,
    0x8B, 0xD4, 0xC5, 0x94, 0xE7, 0x65, 0x47, 0x84, 0x1E, 0xE5, 0x79, 0x10, 0xFB, 0x98, 0x93, 0x47,
    0xB9, 0x7D, 0x85, 0x12, 0xA6, 0x40, 0x98, 0x2C, 0xF7, 0x92, 0xBC, 0x95, 0x19, 0x32, 0xED, 0xE8,
    0x90, 0x56, 0x0D, 0x65, 0xC1, 0xAA, 0x78, 0xC6, 0x2E, 0x54, 0xFD, 0x5F, 0x54, 0xA1, 0xF6, 0x7E,
    0xE5, 0xE0, 0x5F, 0x61, 0xC1, 0x20, 0xB4, 0xB9, 0xB4, 0x33, 0x08, 0x70, 0xE4, 0xDF, 0x89, 0x56,
    0xED, 0x01, 0x29, 0x46, 0x77, 0x5F, 0x8C, 0xB8, 0xA9, 0xF5, 0x1E, 0x2E, 0xB3, 0xB9, 0xBF, 0xE0,
    0x09, 0xB7, 0x8D, 0x28, 0xD4, 0xA6, 0xC3, 0xB8, 0x1E, 0x1F, 0x07, 0xEB, 0xB4, 0x12, 0x0B, 0x95,
    0xB8, 0x85, 0x30, 0xFD, 0xDC, 0x39, 0x13, 0xD0, 0x7C, 0xDC, 0x8F, 0xED, 0xF9, 0xC9, 0xA3, 0xC1,
};

constexpr uint8_t kPkgDerivedKey3PrivExp[256] = {
    0x32, 0xD9, 0x03, 0x90, 0x8F, 0xBD, 0xB0, 0x8F, 0x57, 0x2B, 0x28, 0x5E, 0x0B, 0x8D, 0xB3, 0xEA,
    0x5C, 0xD1, 0x7E, 0xA8, 0x90, 0x88, 0x8C, 0xDD, 0x6A, 0x80, 0xBB, 0xB1, 0xDF, 0xC1, 0xF7, 0x0D,
    0xAA, 0x32, 0xF0, 0xB7, 0x7C, 0xCB, 0x88, 0x80, 0x0E, 0x8B, 0x64, 0xB0, 0xBE, 0x4C, 0xD6, 0x0E,
    0x9B, 0x8C, 0x1E, 0x2A, 0x64, 0xE1, 0xF3, 0x5C, 0xD7, 0x76, 0x01, 0x41, 0x5E, 0x93, 0x5C, 0x94,
    0xFE, 0xDD, 0x46, 0x62, 0xC3, 0x1B, 0x5A, 0xE2, 0xA0, 0xBC, 0x2D, 0xEB, 0xC3, 0x98, 0x0A, 0xA7,
    0xB7, 0x85, 0x69, 0x70, 0x68, 0x2B, 0x64, 0x4A, 0xB3, 0x1F, 0xCC, 0x7D, 0xDC, 0x7C, 0x26, 0xF4,
    0x77, 0xF6, 0x5C, 0xF2, 0xAE, 0x5A, 0x44, 0x2D, 0xD3, 0xAB, 0x16, 0x62, 0x04, 0x19, 0xBA, 0xFB,
    0x90, 0xFF, 0xE2, 0x30, 0x50, 0x89, 0x6E, 0xCB, 0x56, 0xB2, 0xEB, 0xC0, 0x91, 0x16, 0x92, 0x5E,
    0x30, 0x8E, 0xAE, 0xC7, 0x94, 0x5D, 0xFD, 0x35, 0xE1, 0x20, 0xF8, 0xAD, 0x3E, 0xBC, 0x08, 0xBF,
    0xC0, 0x36, 0x74, 0x9F, 0xD5, 0xBB, 0x52, 0x08, 0xFD, 0x06, 0x66, 0xF3, 0x7A, 0xB3, 0x04, 0xF4,
    0x75, 0x29, 0x5D, 0xE9, 0x5F, 0xAA, 0x10, 0x30, 0xB2, 0x0F, 0x5A, 0x1A, 0xC1, 0x2A, 0xB3, 0xFE,
    0xCB, 0x21, 0xAD, 0x80, 0xEC, 0x8F, 0x20, 0x09, 0x1C, 0xDB, 0xC5, 0x58, 0x94, 0xC2, 0x9C, 0xC6,
    0xCE, 0x82, 0x65, 0x3E, 0x57, 0x90, 0xBC, 0xA9, 0x8B, 0x06, 0xB4, 0xF0, 0x72, 0xF6, 0x77, 0xDF,
    0x98, 0x64, 0xF1, 0xEC, 0xFE, 0x37, 0x2D, 0xBC, 0xAE, 0x8C, 0x08, 0x81, 0x1F, 0xC3, 0xC9, 0x89,
    0x1A, 0xC7, 0x42, 0x82, 0x4B, 0x2E, 0xDC, 0x8E, 0x8D, 0x73, 0xCE, 0xB1, 0xCC, 0x01, 0xD9, 0x08,
    0x70, 0x87, 0x3C, 0x44, 0x08, 0xEC, 0x49, 0x8F, 0x81, 0x5A, 0xE2, 0x40, 0xFF, 0x77, 0xFC, 0x0D,
};

constexpr uint8_t kFakeKeysetModulus[256] = {
    0xC6, 0xCF, 0x71, 0xE7, 0xE5, 0x9A, 0xF0, 0xD1, 0x2A, 0x2C, 0x45, 0x8B, 0xF9, 0x2A, 0x0E, 0xC1,
    0x43, 0x05, 0x8B, 0xC3, 0x71, 0x17, 0x80, 0x1D, 0xCD, 0x49, 0x7D, 0xDE, 0x35, 0x9D, 0x25, 0x9B,
    0xA0, 0xD7, 0xA0, 0xF2, 0x7D, 0x6C, 0x08, 0x7E, 0xAA, 0x55, 0x02, 0x68, 0x2B, 0x23, 0xC6, 0x44,
    0xB8, 0x44, 0x18, 0xEB, 0x56, 0xCF, 0x16, 0xA2, 0x48, 0x03, 0xC9, 0xE7, 0x4F, 0x87, 0xEB, 0x3D,
    0x30, 0xC3, 0x15, 0x88, 0xBF, 0x20, 0xE7, 0x9D, 0xFF, 0x77, 0x0C, 0xDE, 0x1D, 0x24, 0x1E, 0x63,
    0xA9, 0x4F, 0x8A, 0xBF, 0x5B, 0xBE, 0x60, 0x19, 0x68, 0x33, 0x3B, 0xFC, 0xED, 0x9F, 0x47, 0x4E,
    0x5F, 0xF8, 0xEA, 0xCB, 0x3D, 0x00, 0xBD, 0x67, 0x01, 0xF9, 0x2C, 0x6D, 0xC6, 0xAC, 0x13, 0x64,
    0xE7, 0x67, 0x14, 0xF3, 0xDC, 0x52, 0x69, 0x6A, 0xB9, 0x83, 0x2C, 0x42, 0x30, 0x13, 0x1B, 0xB2,
    0xD8, 0xA5, 0x02, 0x0D, 0x79, 0xED, 0x96, 0xB1, 0x0D, 0xF8, 0xCC, 0x0C, 0xDF, 0x81, 0x95, 0x4F,
    0x03, 0x58, 0x09, 0x57, 0x0E, 0x80, 0x69, 0x2E, 0xFE, 0xFF, 0x52, 0x77, 0xEA, 0x75, 0x28, 0xA8,
    0xFB, 0xC9, 0xBE, 0xBF, 0x9F, 0xBB, 0xB7, 0x79, 0x8E, 0x18, 0x05, 0xE1, 0x80, 0xBD, 0x50, 0x34,
    0x94, 0x81, 0xD3, 0x53, 0xC2, 0x69, 0xA2, 0xD2, 0x4C, 0xCF, 0x6C, 0xF4, 0x57, 0x2C, 0x10, 0x4A,
    0x3F, 0xFB, 0x22, 0xFD, 0x8B, 0x97, 0xE2, 0xC9, 0x5B, 0xA6, 0x2B, 0xCD, 0xD6, 0x1B, 0x6B, 0xDB,
    0x68, 0x7F, 0x4B, 0xC2, 0xA0, 0x50, 0x34, 0xC0, 0x05, 0xE5, 0x8D, 0xEF, 0x24, 0x67, 0xFF, 0x93,
    0x40, 0xCF, 0x2D, 0x62, 0xA2, 0xA0, 0x50, 0xB1, 0xF1, 0x3A, 0xA8, 0x3D, 0xFD, 0x80, 0xD1, 0xF9,
    0xB8, 0x05, 0x22, 0xAF, 0xC8, 0x35, 0x45, 0x90, 0x58, 0x8E, 0xE3, 0x3A, 0x7C, 0xBD, 0x3E, 0x27,
};

constexpr uint8_t kFakeKeysetPrivExp[256] = {
    0x7F, 0x76, 0xCD, 0x0E, 0xE2, 0xD4, 0xDE, 0x05, 0x1C, 0xC6, 0xD9, 0xA8, 0x0E, 0x8D, 0xFA, 0x7B,
    0xCA, 0x1E, 0xAA, 0x27, 0x1A, 0x40, 0xF8, 0xF1, 0x22, 0x87, 0x35, 0xDD, 0xDB, 0xFD, 0xEE, 0xF8,
    0xC2, 0xBC, 0xBD, 0x01, 0xFB, 0x8B, 0xE2, 0x3E, 0x63, 0xB2, 0xB1, 0x22, 0x5C, 0x56, 0x49, 0x6E,
    0x11, 0xBE, 0x07, 0x44, 0x0B, 0x9A, 0x26, 0x66, 0xD1, 0x49, 0x2C, 0x8F, 0xD3, 0x1B, 0xCF, 0xA4,
    0xA1, 0xB8, 0xD1, 0xFB, 0xA4, 0x9E, 0xD2, 0x21, 0x28, 0x83, 0x09, 0x8A, 0xF6, 0xA0, 0x0B, 0xA3,
    0xD6, 0x0F, 0x9B, 0x63, 0x68, 0xCC, 0xBC, 0x0C, 0x4E, 0x14, 0x5B, 0x27, 0xA4, 0xA9, 0xF4, 0x2B,
    0xB9, 0xB8, 0x7B, 0xC0, 0xE6, 0x51, 0xAD, 0x1D, 0x77, 0xD4, 0x6B, 0xB9, 0xCE, 0x20, 0xD1, 0x26,
    0x66, 0x7E, 0x5E, 0x9E, 0xA2, 0xE9, 0x6B, 0x90, 0xF3, 0x73, 0xB8, 0x52, 0x8F, 0x44, 0x11, 0x03,
    0x0C, 0x13, 0x97, 0x39, 0x3D, 0x13, 0x22, 0x58, 0xD5, 0x43, 0x82, 0x49, 0xDA, 0x6E, 0x7C, 0xA1,
    0xC5, 0x8C, 0xA5, 0xB0, 0x09, 0xE0, 0xCE, 0x3D, 0xDF, 0xF4, 0x9D, 0x3C, 0x97, 0x15, 0xE2, 0x6A,
    0xC7, 0x2B, 0x3C, 0x50, 0x93, 0x23, 0xDB, 0xBA, 0x4A, 0x22, 0x66, 0x44, 0xAC, 0x78, 0xBB, 0x0E,
    0x1A, 0x27, 0x43, 0xB5, 0x71, 0x67, 0xAF, 0xF4, 0xAB, 0x48, 0x46, 0x93, 0x73, 0xD0, 0x42, 0xAB,
    0x93, 0x63, 0xE5, 0x6C, 0x9A, 0xDE, 0x50, 0x24, 0xC0, 0x23, 0x7D, 0x99, 0x79, 0x3F, 0x22, 0x07,
    0xE0, 0xC1, 0x48, 0x56, 0x1B, 0xDF, 0x83, 0x09, 0x12, 0xB4, 0x2D, 0x45, 0x6B, 0xC9, 0xC0, 0x68,
    0x85, 0x99, 0x90, 0x79, 0x96, 0x1A, 0xD7, 0xF5, 0x4D, 0x1F, 0x37, 0x83, 0x40, 0x4A, 0xEC, 0x39,
    0x37, 0xA6, 0x80, 0x92, 0x7D, 0xC5, 0x80, 0xC7, 0xD6, 0x6F, 0xFE, 0x8A, 0x79, 0x89, 0xC6, 0xB1,
};

// ============================================================================
// SHA-256 & HMAC-SHA256 (FIPS 180-4 / RFC 2104)
// ============================================================================

constexpr uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

constexpr uint32_t RotR(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

struct Sha256Ctx {
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    uint64_t bit_len = 0;
    uint8_t buf[64]{};
    size_t buf_len = 0;

    void Transform(const uint8_t block[64]) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = ReadBE32(block + i * 4);
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = RotR(w[i - 15], 7) ^ RotR(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = RotR(w[i - 2], 17) ^ RotR(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = RotR(e, 6) ^ RotR(e, 11) ^ RotR(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = h + S1 + ch + kSha256K[i] + w[i];
            const uint32_t S0 = RotR(a, 2) ^ RotR(a, 13) ^ RotR(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = S0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    void Update(const uint8_t* data, size_t len) {
        // buf_len is maintained in [0, sizeof(buf)); keep the precondition explicit so
        // optimized host builds can prove the partial-block copy cannot underflow `take`.
        if (buf_len >= sizeof(buf)) std::abort();
        bit_len += uint64_t(len) * 8u;
        size_t i = 0;
        if (buf_len > 0) {
            const size_t take = sizeof(buf) - buf_len;
            if (len >= take) {
                std::memcpy(buf + buf_len, data, take);
                Transform(buf);
                buf_len = 0;
                i = take;
            }
        }
        while (len - i >= sizeof(buf)) {
            Transform(data + i);
            i += sizeof(buf);
        }
        if (i < len) {
            const size_t remaining = len - i;
            std::memcpy(buf + buf_len, data + i, remaining);
            buf_len += remaining;
        }
    }

    std::array<uint8_t, 32> Final() {
        buf[buf_len++] = 0x80;
        if (buf_len > 56) {
            std::memset(buf + buf_len, 0, 64 - buf_len);
            Transform(buf);
            buf_len = 0;
        }
        std::memset(buf + buf_len, 0, 56 - buf_len);
        WriteBE32(buf + 56, static_cast<uint32_t>(bit_len >> 32));
        WriteBE32(buf + 60, static_cast<uint32_t>(bit_len));
        Transform(buf);

        std::array<uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i) {
            WriteBE32(out.data() + i * 4, state[i]);
        }
        return out;
    }
};

// ============================================================================
// AES-128 (FIPS 197) + CBC + XTS (IEEE P1619)
// ============================================================================

constexpr uint8_t kAesSbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16,
};

constexpr uint8_t kAesInvSbox[256] = {
    0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
    0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
    0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
    0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
    0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
    0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
    0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
    0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
    0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
    0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
    0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
    0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
    0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
    0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
    0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
    0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d,
};

constexpr uint8_t kAesRcon[11] = {0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36};

constexpr uint8_t GfMul2(uint8_t x) {
    return static_cast<uint8_t>((x << 1) ^ ((x & 0x80u) ? 0x1bu : 0x00u));
}
constexpr uint8_t GfMul(uint8_t x, uint8_t y) {
    uint8_t r = 0;
    for (int i = 0; i < 8; ++i) {
        if (y & 1u) r ^= x;
        x = GfMul2(x);
        y >>= 1;
    }
    return r;
}

struct Aes128Schedule {
    uint8_t rk[176]{};

    explicit Aes128Schedule(const uint8_t key[16]) {
        std::memcpy(rk, key, 16);
        uint8_t temp[4];
        int bytes_gen = 16;
        int rcon_iter = 1;
        while (bytes_gen < 176) {
            std::memcpy(temp, rk + bytes_gen - 4, 4);
            if (bytes_gen % 16 == 0) {
                const uint8_t t = temp[0];
                temp[0] = static_cast<uint8_t>(kAesSbox[temp[1]] ^ kAesRcon[rcon_iter++]);
                temp[1] = kAesSbox[temp[2]];
                temp[2] = kAesSbox[temp[3]];
                temp[3] = kAesSbox[t];
            }
            for (int i = 0; i < 4; ++i) {
                rk[bytes_gen] = static_cast<uint8_t>(rk[bytes_gen - 16] ^ temp[i]);
                ++bytes_gen;
            }
        }
    }

    void Encrypt(const uint8_t in[16], uint8_t out[16]) const {
        uint8_t s[16];
        for (int i = 0; i < 16; ++i) s[i] = static_cast<uint8_t>(in[i] ^ rk[i]);

        for (int round = 1; round <= 9; ++round) {
            for (int i = 0; i < 16; ++i) s[i] = kAesSbox[s[i]];
            // ShiftRows
            uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
            t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
            t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
            // MixColumns
            for (int c = 0; c < 4; ++c) {
                const int idx = c * 4;
                const uint8_t a0 = s[idx], a1 = s[idx + 1], a2 = s[idx + 2], a3 = s[idx + 3];
                const uint8_t xr = static_cast<uint8_t>(a0 ^ a1 ^ a2 ^ a3);
                s[idx + 0] ^= static_cast<uint8_t>(xr ^ GfMul2(static_cast<uint8_t>(a0 ^ a1)));
                s[idx + 1] ^= static_cast<uint8_t>(xr ^ GfMul2(static_cast<uint8_t>(a1 ^ a2)));
                s[idx + 2] ^= static_cast<uint8_t>(xr ^ GfMul2(static_cast<uint8_t>(a2 ^ a3)));
                s[idx + 3] ^= static_cast<uint8_t>(xr ^ GfMul2(static_cast<uint8_t>(a3 ^ a0)));
            }
            for (int i = 0; i < 16; ++i) s[i] ^= rk[round * 16 + i];
        }

        for (int i = 0; i < 16; ++i) s[i] = kAesSbox[s[i]];
        uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
        t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
        t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
        for (int i = 0; i < 16; ++i) out[i] = static_cast<uint8_t>(s[i] ^ rk[160 + i]);
    }

    void Decrypt(const uint8_t in[16], uint8_t out[16]) const {
        uint8_t s[16];
        for (int i = 0; i < 16; ++i) s[i] = static_cast<uint8_t>(in[i] ^ rk[160 + i]);

        for (int round = 9; round >= 1; --round) {
            // InvShiftRows
            uint8_t t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
            t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
            t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
            for (int i = 0; i < 16; ++i) s[i] = kAesInvSbox[s[i]];
            for (int i = 0; i < 16; ++i) s[i] ^= rk[round * 16 + i];
            // InvMixColumns
            for (int c = 0; c < 4; ++c) {
                const int idx = c * 4;
                const uint8_t a0 = s[idx], a1 = s[idx + 1], a2 = s[idx + 2], a3 = s[idx + 3];
                s[idx + 0] = static_cast<uint8_t>(GfMul(a0, 0x0e) ^ GfMul(a1, 0x0b) ^ GfMul(a2, 0x0d) ^ GfMul(a3, 0x09));
                s[idx + 1] = static_cast<uint8_t>(GfMul(a0, 0x09) ^ GfMul(a1, 0x0e) ^ GfMul(a2, 0x0b) ^ GfMul(a3, 0x0d));
                s[idx + 2] = static_cast<uint8_t>(GfMul(a0, 0x0d) ^ GfMul(a1, 0x09) ^ GfMul(a2, 0x0e) ^ GfMul(a3, 0x0b));
                s[idx + 3] = static_cast<uint8_t>(GfMul(a0, 0x0b) ^ GfMul(a1, 0x0d) ^ GfMul(a2, 0x09) ^ GfMul(a3, 0x0e));
            }
        }

        uint8_t t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
        t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
        t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
        for (int i = 0; i < 16; ++i) s[i] = kAesInvSbox[s[i]];
        for (int i = 0; i < 16; ++i) out[i] = static_cast<uint8_t>(s[i] ^ rk[i]);
    }
};

void XtsTransformSector(std::span<uint8_t> sector,
                        uint64_t sector_num,
                        const Aes128Schedule& data_sched,
                        const Aes128Schedule& tweak_sched,
                        bool encrypt) {
    uint8_t tweak[16]{};
    WriteLE64(tweak, sector_num);
    uint8_t enc_tweak[16]{};
    tweak_sched.Encrypt(tweak, enc_tweak);

    uint8_t block[16]{};
    for (size_t off = 0; off + 16 <= sector.size(); off += 16) {
        for (size_t i = 0; i < 16; ++i) {
            block[i] = static_cast<uint8_t>(sector[off + i] ^ enc_tweak[i]);
        }
        if (encrypt) {
            data_sched.Encrypt(block, block);
        } else {
            data_sched.Decrypt(block, block);
        }
        for (size_t i = 0; i < 16; ++i) {
            sector[off + i] = static_cast<uint8_t>(block[i] ^ enc_tweak[i]);
        }

        uint8_t feedback = 0;
        for (int k = 0; k < 16; ++k) {
            const uint8_t tmp = enc_tweak[k];
            enc_tweak[k] = static_cast<uint8_t>((tmp << 1) | feedback);
            feedback = static_cast<uint8_t>((tmp & 0x80u) >> 7);
        }
        if (feedback != 0) {
            enc_tweak[0] ^= 0x87u;
        }
    }
}

// ============================================================================
// 2048-bit Big Integer Modular Exponentiation (RSA-2048)
// ============================================================================

struct Big2048 {
    std::array<uint32_t, 64> w{}; // little-endian limbs

    static Big2048 FromBEBytes(const uint8_t be[256]) {
        Big2048 out;
        for (size_t i = 0; i < 64; ++i) {
            const size_t src = (63 - i) * 4;
            out.w[i] = ReadBE32(be + src);
        }
        return out;
    }

    std::array<uint8_t, 256> ToBEBytes() const {
        std::array<uint8_t, 256> out{};
        for (size_t i = 0; i < 64; ++i) {
            WriteBE32(out.data() + (63 - i) * 4, w[i]);
        }
        return out;
    }

    bool GetBit(int bit) const {
        return ((w[static_cast<size_t>(bit >> 5)] >> (bit & 31)) & 1u) != 0;
    }
};

Big2048 ModMul2048(const Big2048& a, const Big2048& b, const Big2048& mod) {
    std::array<uint32_t, 128> prod{};
    for (size_t i = 0; i < 64; ++i) {
        uint64_t carry = 0;
        const uint64_t ai = a.w[i];
        if (ai == 0) continue;
        for (size_t j = 0; j < 64; ++j) {
            const uint64_t cur = prod[i + j] + ai * uint64_t(b.w[j]) + carry;
            prod[i + j] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
        }
        prod[i + 64] = static_cast<uint32_t>(carry);
    }

    std::array<uint32_t, 65> rem{};
    auto ge_mod = [&](const std::array<uint32_t, 65>& r) -> bool {
        if (r[64] != 0) return true;
        for (int k = 63; k >= 0; --k) {
            if (r[static_cast<size_t>(k)] != mod.w[static_cast<size_t>(k)]) {
                return r[static_cast<size_t>(k)] > mod.w[static_cast<size_t>(k)];
            }
        }
        return true;
    };
    auto sub_mod = [&](std::array<uint32_t, 65>& r) {
        uint64_t borrow = 0;
        for (size_t k = 0; k < 64; ++k) {
            const uint64_t lhs = r[k];
            const uint64_t rhs = uint64_t(mod.w[k]) + borrow;
            if (lhs >= rhs) {
                r[k] = static_cast<uint32_t>(lhs - rhs);
                borrow = 0;
            } else {
                r[k] = static_cast<uint32_t>((uint64_t(1) << 32) + lhs - rhs);
                borrow = 1;
            }
        }
        r[64] = static_cast<uint32_t>(r[64] - borrow);
    };

    int top_bit = 4095;
    while (top_bit > 0 && ((prod[static_cast<size_t>(top_bit >> 5)] >> (top_bit & 31)) & 1u) == 0) {
        --top_bit;
    }

    for (int bit = top_bit; bit >= 0; --bit) {
        uint32_t carry = (prod[static_cast<size_t>(bit >> 5)] >> (bit & 31)) & 1u;
        for (size_t k = 0; k < 65; ++k) {
            const uint32_t next_carry = rem[k] >> 31;
            rem[k] = (rem[k] << 1) | carry;
            carry = next_carry;
        }
        if (ge_mod(rem)) {
            sub_mod(rem);
        }
    }

    Big2048 out;
    for (size_t k = 0; k < 64; ++k) out.w[k] = rem[k];
    return out;
}

std::array<uint8_t, 256> Rsa2048ModExp(const uint8_t base_be[256],
                                       const uint8_t exp_be[256],
                                       const uint8_t mod_be[256]) {
    const Big2048 base = Big2048::FromBEBytes(base_be);
    const Big2048 exp = Big2048::FromBEBytes(exp_be);
    const Big2048 mod = Big2048::FromBEBytes(mod_be);

    Big2048 result{};
    result.w[0] = 1;

    int top_bit = 2047;
    while (top_bit >= 0 && !exp.GetBit(top_bit)) {
        --top_bit;
    }
    for (int bit = top_bit; bit >= 0; --bit) {
        result = ModMul2048(result, result, mod);
        if (exp.GetBit(bit)) {
            result = ModMul2048(result, base, mod);
        }
    }
    return result.ToBEBytes();
}

// ============================================================================
// Virtual Random-Access Reader Hierarchy (Raw File -> AES-XTS -> Chunked -> PFSC)
// ============================================================================

class IByteReader {
public:
    virtual ~IByteReader() = default;
    virtual bool Read(uint64_t pos, uint8_t* dst, size_t len) = 0;
};

class SubFileReader final : public IByteReader {
public:
    SubFileReader(std::FILE* f, uint64_t base_offset, uint64_t max_len)
        : file_(f), base_(base_offset), max_len_(max_len) {}

    bool Read(uint64_t pos, uint8_t* dst, size_t len) override {
        if (len == 0) return true;
        if (!file_ || pos > max_len_ || len > max_len_ - pos) return false;
        if (Seek64(file_, base_ + pos) != 0) return false;
        return std::fread(dst, 1, len, file_) == len;
    }

private:
    std::FILE* file_ = nullptr;
    uint64_t base_ = 0;
    uint64_t max_len_ = 0;
};

class XtsPfsReader final : public IByteReader {
public:
    XtsPfsReader(IByteReader* inner,
                 const uint8_t data_key[16],
                 const uint8_t tweak_key[16],
                 uint32_t start_sector,
                 uint32_t sector_size = 0x1000)
        : inner_(inner),
          data_sched_(data_key),
          tweak_sched_(tweak_key),
          start_sector_(start_sector),
          sector_size_(sector_size),
          cached_buf_(sector_size) {}

    bool Read(uint64_t pos, uint8_t* dst, size_t len) override {
        while (len > 0) {
            const uint64_t sector_idx = pos / sector_size_;
            const size_t off_in_sec = static_cast<size_t>(pos - sector_idx * sector_size_);
            if (!EnsureSector(sector_idx)) return false;
            const size_t take = std::min<size_t>(len, sector_size_ - off_in_sec);
            std::memcpy(dst, cached_buf_.data() + off_in_sec, take);
            dst += take;
            pos += take;
            len -= take;
        }
        return true;
    }

private:
    bool EnsureSector(uint64_t sector_idx) {
        if (cached_sector_ == sector_idx) return true;
        if (!inner_->Read(sector_idx * sector_size_, cached_buf_.data(), sector_size_)) {
            return false;
        }
        if (sector_idx >= start_sector_) {
            XtsTransformSector(cached_buf_, sector_idx, data_sched_, tweak_sched_, false);
        }
        cached_sector_ = sector_idx;
        return true;
    }

    IByteReader* inner_ = nullptr;
    Aes128Schedule data_sched_;
    Aes128Schedule tweak_sched_;
    uint32_t start_sector_ = 16;
    uint32_t sector_size_ = 0x1000;
    uint64_t cached_sector_ = ~uint64_t(0);
    std::vector<uint8_t> cached_buf_;
};

class OffsetViewReader final : public IByteReader {
public:
    OffsetViewReader(IByteReader* inner, uint64_t offset) : inner_(inner), offset_(offset) {}
    bool Read(uint64_t pos, uint8_t* dst, size_t len) override {
        return inner_->Read(offset_ + pos, dst, len);
    }

private:
    IByteReader* inner_ = nullptr;
    uint64_t offset_ = 0;
};

class ChunkedBlocksReader final : public IByteReader {
public:
    ChunkedBlocksReader(IByteReader* inner, uint32_t block_size, std::vector<int32_t> blocks)
        : inner_(inner), block_size_(block_size), blocks_(std::move(blocks)) {}

    bool Read(uint64_t pos, uint8_t* dst, size_t len) override {
        while (len > 0) {
            const size_t blk_idx = static_cast<size_t>(pos / block_size_);
            if (blk_idx >= blocks_.size() || blocks_[blk_idx] < 0) return false;
            const size_t off_in_blk = static_cast<size_t>(pos % block_size_);
            const size_t take = std::min<size_t>(len, block_size_ - off_in_blk);
            const uint64_t phys = uint64_t(static_cast<uint32_t>(blocks_[blk_idx])) * block_size_ + off_in_blk;
            if (!inner_->Read(phys, dst, take)) return false;
            dst += take;
            pos += take;
            len -= take;
        }
        return true;
    }

private:
    IByteReader* inner_ = nullptr;
    uint32_t block_size_ = 0x10000;
    std::vector<int32_t> blocks_;
};

class PfscDecompressReader final : public IByteReader {
public:
    static std::unique_ptr<PfscDecompressReader> Open(IByteReader* inner, std::string& out_error) {
        uint8_t hdr[0x30]{};
        if (!inner->Read(0, hdr, sizeof(hdr))) {
            out_error = "Failed to read PFSC header";
            return nullptr;
        }
        const uint32_t magic = ReadLE32(hdr + 0x00);
        if (magic != 0x43534650u) { // "PFSC"
            out_error = "Invalid PFSC magic";
            return nullptr;
        }
        const uint32_t block_sz = ReadLE32(hdr + 0x0C);
        const uint64_t block_sz2 = ReadLE64(hdr + 0x10);
        const uint64_t block_offsets = ReadLE64(hdr + 0x18);
        const uint64_t data_length = ReadLE64(hdr + 0x28);
        if (block_sz == 0 || block_sz != block_sz2 || block_sz > (16u << 20)) {
            out_error = "Invalid PFSC block size";
            return nullptr;
        }
        const uint64_t num_blocks = (data_length + block_sz2 - 1) / block_sz2;
        if (num_blocks > (64ull << 20)) {
            out_error = "Excessive PFSC block count";
            return nullptr;
        }

        std::vector<uint8_t> raw_map(static_cast<size_t>((num_blocks + 1) * 8));
        if (!inner->Read(block_offsets, raw_map.data(), raw_map.size())) {
            out_error = "Failed to read PFSC sector offset table";
            return nullptr;
        }
        std::vector<uint64_t> sector_map(static_cast<size_t>(num_blocks + 1));
        for (size_t i = 0; i <= num_blocks; ++i) {
            sector_map[i] = ReadLE64(raw_map.data() + i * 8);
        }

        auto reader = std::unique_ptr<PfscDecompressReader>(new PfscDecompressReader());
        reader->inner_ = inner;
        reader->sector_size_ = block_sz;
        reader->data_len_ = data_length;
        reader->sector_map_ = std::move(sector_map);
        reader->cached_buf_.resize(block_sz);
        return reader;
    }

    uint64_t UncompressedLength() const { return data_len_; }

    bool Read(uint64_t pos, uint8_t* dst, size_t len) override {
        if (len == 0) return true;
        if (pos > data_len_ || len > data_len_ - pos) return false;
        while (len > 0) {
            const size_t sec_idx = static_cast<size_t>(pos / sector_size_);
            const size_t off_in_sec = static_cast<size_t>(pos % sector_size_);
            if (!EnsureSector(sec_idx)) return false;
            const size_t take = std::min<size_t>(len, sector_size_ - off_in_sec);
            std::memcpy(dst, cached_buf_.data() + off_in_sec, take);
            dst += take;
            pos += take;
            len -= take;
        }
        return true;
    }

private:
    PfscDecompressReader() = default;

    bool EnsureSector(size_t idx) {
        if (cached_idx_ == idx) return true;
        if (idx + 1 >= sector_map_.size()) return false;
        const uint64_t sec_off = sector_map_[idx];
        const uint64_t next_off = sector_map_[idx + 1];
        if (next_off < sec_off) return false;
        const uint64_t sec_sz = next_off - sec_off;

        if (sec_sz == sector_size_) {
            if (!inner_->Read(sec_off, cached_buf_.data(), sector_size_)) return false;
        } else if (sec_sz == 0 || sec_sz > sector_size_) {
            std::memset(cached_buf_.data(), 0, sector_size_);
        } else {
            comp_buf_.resize(static_cast<size_t>(sec_sz));
            if (!inner_->Read(sec_off, comp_buf_.data(), comp_buf_.size())) return false;

            // Try standard zlib stream first (handles 2-byte zlib header + deflate + Adler32),
            // falling back to raw deflate at +2 (exact LibOrbisPkg DeflateStream behavior).
            uLongf dest_len = static_cast<uLongf>(sector_size_);
            int zrc = ::uncompress(cached_buf_.data(), &dest_len, comp_buf_.data(),
                                   static_cast<uLong>(comp_buf_.size()));
            if (zrc != Z_OK && comp_buf_.size() > 2) {
                z_stream zs{};
                zs.next_in = comp_buf_.data() + 2;
                zs.avail_in = static_cast<uInt>(comp_buf_.size() - 2);
                zs.next_out = cached_buf_.data();
                zs.avail_out = static_cast<uInt>(sector_size_);
                if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;
                const int irc = inflate(&zs, Z_FINISH);
                const uLong produced = zs.total_out;
                inflateEnd(&zs);
                if (irc != Z_STREAM_END && irc != Z_OK && produced == 0) {
                    return false;
                }
                if (produced < sector_size_) {
                    std::memset(cached_buf_.data() + produced, 0, sector_size_ - produced);
                }
            } else if (zrc != Z_OK) {
                return false;
            } else if (dest_len < sector_size_) {
                std::memset(cached_buf_.data() + dest_len, 0, sector_size_ - dest_len);
            }
        }
        cached_idx_ = idx;
        return true;
    }

    IByteReader* inner_ = nullptr;
    uint32_t sector_size_ = 0x10000;
    uint64_t data_len_ = 0;
    std::vector<uint64_t> sector_map_;
    size_t cached_idx_ = ~size_t(0);
    std::vector<uint8_t> cached_buf_;
    std::vector<uint8_t> comp_buf_;
};

// ============================================================================
// PFS Filesystem Parser (Superblock + DinodeD32/S32/D64/S64 + Directory Tree)
// ============================================================================

struct PfsInode {
    uint16_t mode = 0;
    uint32_t flags = 0;
    uint64_t size = 0;
    uint64_t size_compressed = 0;
    uint32_t blocks = 0;
    std::array<int32_t, 12> db{};
    std::array<int32_t, 5> ib{};
};

struct PfsFileEntry {
    std::string rel_path; // relative to uroot
    uint32_t ino = 0;
    uint64_t size = 0;
    uint64_t size_compressed = 0;
    uint32_t flags = 0;
    uint64_t contiguous_offset = 0;
    std::vector<int32_t> blocks; // empty if contiguous
};

class PfsVolume {
public:
    bool Open(IByteReader* raw_reader,
              uint64_t pfs_flags,
              const uint8_t* ekpfs_or_null,
              std::string& out_error) {
        uint8_t sb[0x400]{};
        if (!raw_reader->Read(0, sb, sizeof(sb))) {
            out_error = "Failed to read PFS superblock";
            return false;
        }
        const int64_t version = static_cast<int64_t>(ReadLE64(sb + 0x00));
        const int64_t magic = static_cast<int64_t>(ReadLE64(sb + 0x08));
        if (version != 1 || magic != 20130315) {
            out_error = "Invalid PFS superblock magic/version";
            return false;
        }

        mode_ = ReadLE16(sb + 0x1C);
        block_size_ = ReadLE32(sb + 0x20);
        const uint64_t dinode_count = ReadLE64(sb + 0x30);
        const uint64_t dinode_block_count = ReadLE64(sb + 0x40);
        std::array<uint8_t, 16> seed{};
        std::memcpy(seed.data(), sb + 0x370, 16);

        if (block_size_ < 0x1000 || block_size_ > (16u << 20) || dinode_count == 0 || dinode_count > 1000000) {
            out_error = "Invalid PFS superblock geometry";
            return false;
        }

        active_reader_ = raw_reader;
        if ((mode_ & 0x4u) != 0) { // Encrypted
            if (!ekpfs_or_null) {
                out_error = "PFS image is encrypted, but ekpfs key is missing";
                return false;
            }
            uint8_t tweak_key[16]{};
            uint8_t data_key[16]{};
            const bool new_crypt = (pfs_flags & 0x2000000000000000ULL) != 0;
            pkg_detail::PfsGenEncKey(std::span<const uint8_t, 32>(ekpfs_or_null, 32), seed, new_crypt, tweak_key, data_key);
            const uint32_t xts_start_sector = block_size_ / 0x1000u;
            xts_reader_ = std::make_unique<XtsPfsReader>(raw_reader, data_key, tweak_key, xts_start_sector, 0x1000u);
            active_reader_ = xts_reader_.get();
        }

        const bool is_signed = (mode_ & 0x1u) != 0;
        const bool is_64 = (mode_ & 0x2u) != 0;
        const size_t dinode_size = is_signed ? (is_64 ? 0x310u : 0x2C8u) : (is_64 ? 0xF8u : 0xA8u);
        const size_t max_per_block = block_size_ / dinode_size;
        if (max_per_block == 0) {
            out_error = "Invalid PFS dinode size";
            return false;
        }

        inodes_.resize(static_cast<size_t>(dinode_count));
        std::vector<uint8_t> blk(block_size_);
        size_t loaded = 0;
        for (uint64_t b = 0; b < dinode_block_count && loaded < dinode_count; ++b) {
            const uint64_t pos = uint64_t(block_size_) * (1u + b);
            if (!active_reader_->Read(pos, blk.data(), block_size_)) {
                out_error = "Failed to read PFS dinode table";
                return false;
            }
            for (size_t j = 0; j < max_per_block && loaded < dinode_count; ++j) {
                inodes_[loaded++] = ParseInode(blk.data() + j * dinode_size, is_signed, is_64);
            }
        }

        // Find uroot inside super-root (inode 0).
        uint32_t uroot_ino = UINT32_MAX;
        if (!ScanDirectory(0, [&](uint32_t child_ino, int32_t type, const std::string& name) {
                if (type == 3 && name == "uroot") {
                    uroot_ino = child_ino;
                }
                return true;
            })) {
            out_error = "Failed to read PFS root directory";
            return false;
        }
        if (uroot_ino == UINT32_MAX || uroot_ino >= inodes_.size()) {
            out_error = "PFS image has no uroot directory";
            return false;
        }
        uroot_ino_ = uroot_ino;
        return true;
    }

    bool CollectAllFiles(std::vector<PfsFileEntry>& out_files, std::string& out_error) {
        return WalkTree(uroot_ino_, "", 0, out_files, out_error);
    }

    std::unique_ptr<IByteReader> OpenFileReader(const PfsFileEntry& f, bool decompress_pfsc, std::string& out_error) {
        std::unique_ptr<IByteReader> base;
        if (!f.blocks.empty()) {
            base = std::make_unique<ChunkedBlocksReader>(active_reader_, block_size_, f.blocks);
        } else {
            base = std::make_unique<OffsetViewReader>(active_reader_, f.contiguous_offset);
        }

        if (!decompress_pfsc) {
            return base;
        }

        uint8_t magic_probe[4]{};
        const bool maybe_compressed = (f.size != f.size_compressed) || ((f.flags & 0x1u) != 0);
        if (maybe_compressed && f.size >= 0x30 && base->Read(0, magic_probe, 4) &&
            ReadLE32(magic_probe) == 0x43534650u) {
            struct OwningPfsc final : public IByteReader {
                std::unique_ptr<IByteReader> raw;
                std::unique_ptr<PfscDecompressReader> pfsc;
                bool Read(uint64_t pos, uint8_t* dst, size_t len) override {
                    return pfsc->Read(pos, dst, len);
                }
            };
            auto wrapper = std::make_unique<OwningPfsc>();
            wrapper->pfsc = PfscDecompressReader::Open(base.get(), out_error);
            if (!wrapper->pfsc) return nullptr;
            wrapper->raw = std::move(base);
            return wrapper;
        }
        return base;
    }

private:
    static PfsInode ParseInode(const uint8_t* p, bool is_signed, bool is_64) {
        PfsInode ino{};
        ino.mode = ReadLE16(p + 0x00);
        ino.flags = ReadLE32(p + 0x04);
        ino.size = ReadLE64(p + 0x08);
        ino.size_compressed = ReadLE64(p + 0x10);
        ino.blocks = ReadLE32(p + 0x58);
        const size_t ptr_base = is_64 ? 0x60u : 0x5Cu;

        if (!is_signed && !is_64) {
            for (size_t i = 0; i < 12; ++i) ino.db[i] = static_cast<int32_t>(ReadLE32(p + ptr_base + i * 4));
            for (size_t i = 0; i < 5; ++i) ino.ib[i] = static_cast<int32_t>(ReadLE32(p + ptr_base + 48 + i * 4));
        } else if (is_signed && !is_64) {
            for (size_t i = 0; i < 12; ++i) ino.db[i] = static_cast<int32_t>(ReadLE32(p + ptr_base + i * 36 + 32));
            for (size_t i = 0; i < 5; ++i) ino.ib[i] = static_cast<int32_t>(ReadLE32(p + ptr_base + 12 * 36 + i * 36 + 32));
        } else if (!is_signed && is_64) {
            for (size_t i = 0; i < 12; ++i) ino.db[i] = static_cast<int32_t>(ReadLE64(p + ptr_base + i * 8));
            for (size_t i = 0; i < 5; ++i) ino.ib[i] = static_cast<int32_t>(ReadLE64(p + ptr_base + 96 + i * 8));
        } else {
            for (size_t i = 0; i < 12; ++i) ino.db[i] = static_cast<int32_t>(ReadLE64(p + ptr_base + i * 40 + 32));
            for (size_t i = 0; i < 5; ++i) ino.ib[i] = static_cast<int32_t>(ReadLE64(p + ptr_base + 12 * 40 + i * 40 + 32));
        }
        return ino;
    }

    std::vector<int32_t> ResolveInodeBlocks(const PfsInode& ino, bool force_list) {
        std::vector<int32_t> blocks;
        if (ino.blocks == 0) return blocks;
        if (!force_list && (ino.blocks == 1 || ino.db[1] == -1)) {
            return blocks; // contiguous starting at db[0]
        }
        if (ino.blocks == 1) {
            blocks.push_back(ino.db[0]);
            return blocks;
        }
        if (ino.db[1] == -1) {
            blocks.resize(ino.blocks);
            for (uint32_t i = 0; i < ino.blocks; ++i) {
                blocks[i] = ino.db[0] + static_cast<int32_t>(i);
            }
            return blocks;
        }

        const bool is_signed = (mode_ & 0x1u) != 0;
        const bool is_64 = (mode_ & 0x2u) != 0;
        const size_t entry_sz = is_signed ? (is_64 ? 40u : 36u) : (is_64 ? 8u : 4u);
        const size_t blk_off = is_signed ? 32u : 0u;
        const size_t per_block = block_size_ / entry_sz;

        blocks.reserve(ino.blocks);
        for (uint32_t i = 0; i < 12 && blocks.size() < ino.blocks; ++i) {
            blocks.push_back(ino.db[i]);
        }

        std::vector<uint8_t> ib_buf(block_size_);
        if (blocks.size() < ino.blocks && ino.ib[0] > 0) {
            if (active_reader_->Read(uint64_t(static_cast<uint32_t>(ino.ib[0])) * block_size_, ib_buf.data(), block_size_)) {
                for (size_t i = 0; i < per_block && blocks.size() < ino.blocks; ++i) {
                    blocks.push_back(static_cast<int32_t>(ReadLE32(ib_buf.data() + i * entry_sz + blk_off)));
                }
            }
        }
        if (blocks.size() < ino.blocks && ino.ib[1] > 0) {
            std::vector<uint8_t> ib2_buf(block_size_);
            if (active_reader_->Read(uint64_t(static_cast<uint32_t>(ino.ib[1])) * block_size_, ib_buf.data(), block_size_)) {
                for (size_t j = 0; j < per_block && blocks.size() < ino.blocks; ++j) {
                    const int32_t ind_blk = static_cast<int32_t>(ReadLE32(ib_buf.data() + j * entry_sz + blk_off));
                    if (ind_blk <= 0) break;
                    if (!active_reader_->Read(uint64_t(static_cast<uint32_t>(ind_blk)) * block_size_, ib2_buf.data(), block_size_)) {
                        break;
                    }
                    for (size_t i = 0; i < per_block && blocks.size() < ino.blocks; ++i) {
                        blocks.push_back(static_cast<int32_t>(ReadLE32(ib2_buf.data() + i * entry_sz + blk_off)));
                    }
                }
            }
        }

        if (!force_list && blocks.size() > 1) {
            bool contiguous = true;
            for (size_t i = 1; i < blocks.size(); ++i) {
                if (blocks[i] != blocks[i - 1] + 1) {
                    contiguous = false;
                    break;
                }
            }
            if (contiguous) blocks.clear();
        }
        return blocks;
    }

    template <typename Callback>
    bool ScanDirectory(uint32_t dir_ino, Callback&& cb) {
        if (dir_ino >= inodes_.size()) return false;
        const PfsInode& ino = inodes_[dir_ino];
        if (ino.blocks == 0 || ino.db[0] < 0) return false;

        std::vector<int32_t> dir_blocks = ResolveInodeBlocks(ino, true);
        std::vector<uint8_t> buf(block_size_);
        for (int32_t blk : dir_blocks) {
            if (blk < 0) return false;
            if (!active_reader_->Read(uint64_t(static_cast<uint32_t>(blk)) * block_size_, buf.data(), block_size_)) {
                return false;
            }
            size_t off = 0;
            while (off + 16 <= block_size_) {
                const uint32_t child_ino = ReadLE32(buf.data() + off + 0);
                const int32_t dtype = static_cast<int32_t>(ReadLE32(buf.data() + off + 4));
                const int32_t name_len = static_cast<int32_t>(ReadLE32(buf.data() + off + 8));
                const int32_t ent_size = static_cast<int32_t>(ReadLE32(buf.data() + off + 12));
                if (ent_size <= 0 || ent_size < 16 || off + static_cast<size_t>(ent_size) > block_size_) {
                    break;
                }
                if (name_len > 0 && 16 + static_cast<size_t>(name_len) <= static_cast<size_t>(ent_size)) {
                    const char* raw_name = reinterpret_cast<const char*>(buf.data() + off + 16);
                    size_t actual_len = 0;
                    while (actual_len < static_cast<size_t>(name_len) && raw_name[actual_len] != '\0') {
                        ++actual_len;
                    }
                    std::string name(raw_name, actual_len);
                    if (!cb(child_ino, dtype, name)) return true;
                }
                off += static_cast<size_t>(ent_size);
            }
        }
        return true;
    }

    bool WalkTree(uint32_t dir_ino,
                  const std::string& prefix,
                  int depth,
                  std::vector<PfsFileEntry>& out_files,
                  std::string& out_error) {
        if (depth > 32) {
            out_error = "Directory tree exceeds maximum depth";
            return false;
        }
        struct SubDir {
            uint32_t ino;
            std::string rel;
        };
        std::vector<SubDir> subdirs;
        const bool ok = ScanDirectory(dir_ino, [&](uint32_t child_ino, int32_t dtype, const std::string& name) {
            if (name.empty() || name == "." || name == ".." ||
                name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
                return true;
            }
            if (child_ino >= inodes_.size()) return true;
            const std::string rel = prefix.empty() ? name : (prefix + "/" + name);
            if (dtype == 2) { // File
                const PfsInode& fi = inodes_[child_ino];
                PfsFileEntry entry;
                entry.rel_path = rel;
                entry.ino = child_ino;
                entry.size = fi.size;
                entry.size_compressed = fi.size_compressed;
                entry.flags = fi.flags;
                entry.contiguous_offset = uint64_t(static_cast<uint32_t>(std::max<int32_t>(0, fi.db[0]))) * block_size_;
                entry.blocks = ResolveInodeBlocks(fi, false);
                out_files.push_back(std::move(entry));
            } else if (dtype == 3) { // Directory
                subdirs.push_back({child_ino, rel});
            }
            return true;
        });
        if (!ok) {
            out_error = "Failed to scan PFS directory " + prefix;
            return false;
        }
        for (const SubDir& sub : subdirs) {
            if (!WalkTree(sub.ino, sub.rel, depth + 1, out_files, out_error)) {
                return false;
            }
        }
        return true;
    }

    uint16_t mode_ = 0;
    uint32_t block_size_ = 0x10000;
    uint32_t uroot_ino_ = 0;
    IByteReader* active_reader_ = nullptr;
    std::unique_ptr<XtsPfsReader> xts_reader_;
    std::vector<PfsInode> inodes_;
};

std::string LowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool ShouldSkipExtractedFile(std::string_view rel_path) {
    const std::string low = LowerAscii(rel_path);
    if (low == "eboot.bin") return true;
    if (low.rfind("sce_module/", 0) == 0) return true;
    return false;
}

bool VerifyDerivedKey(std::span<const uint8_t, 32> dk, const uint8_t expected_digest[32]) {
    const auto h = pkg_detail::Sha256(dk);
    for (size_t i = 0; i < 32; ++i) {
        if ((h[i] ^ dk[i]) != expected_digest[i]) return false;
    }
    return true;
}

} // namespace

// ============================================================================
// pkg_detail public implementations
// ============================================================================

namespace pkg_detail {

std::array<uint8_t, 32> Sha256(std::span<const uint8_t> data) {
    Sha256Ctx ctx;
    if (!data.empty()) ctx.Update(data.data(), data.size());
    return ctx.Final();
}

std::array<uint8_t, 32> HmacSha256(std::span<const uint8_t> key, std::span<const uint8_t> data) {
    uint8_t k_block[64]{};
    if (key.size() > 64) {
        const auto hk = Sha256(key);
        std::memcpy(k_block, hk.data(), 32);
    } else if (!key.empty()) {
        std::memcpy(k_block, key.data(), key.size());
    }

    uint8_t ipad[64];
    uint8_t opad[64];
    for (size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<uint8_t>(k_block[i] ^ 0x36u);
        opad[i] = static_cast<uint8_t>(k_block[i] ^ 0x5cu);
    }

    Sha256Ctx inner;
    inner.Update(ipad, 64);
    if (!data.empty()) inner.Update(data.data(), data.size());
    const auto inner_hash = inner.Final();

    Sha256Ctx outer;
    outer.Update(opad, 64);
    outer.Update(inner_hash.data(), inner_hash.size());
    return outer.Final();
}

void Aes128EncryptBlock(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]) {
    Aes128Schedule sched(key);
    sched.Encrypt(in, out);
}

void Aes128DecryptBlock(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]) {
    Aes128Schedule sched(key);
    sched.Decrypt(in, out);
}

void Aes128CbcEncrypt(std::span<const uint8_t> in, uint8_t* out, const uint8_t key[16], const uint8_t iv[16]) {
    Aes128Schedule sched(key);
    uint8_t prev[16];
    std::memcpy(prev, iv, 16);
    uint8_t block[16];
    for (size_t off = 0; off + 16 <= in.size(); off += 16) {
        for (size_t i = 0; i < 16; ++i) block[i] = static_cast<uint8_t>(in[off + i] ^ prev[i]);
        sched.Encrypt(block, out + off);
        std::memcpy(prev, out + off, 16);
    }
}

void Aes128CbcDecrypt(std::span<const uint8_t> in, uint8_t* out, const uint8_t key[16], const uint8_t iv[16]) {
    Aes128Schedule sched(key);
    uint8_t prev[16];
    std::memcpy(prev, iv, 16);
    uint8_t next_prev[16];
    uint8_t dec[16];
    for (size_t off = 0; off + 16 <= in.size(); off += 16) {
        std::memcpy(next_prev, in.data() + off, 16);
        sched.Decrypt(next_prev, dec);
        for (size_t i = 0; i < 16; ++i) out[off + i] = static_cast<uint8_t>(dec[i] ^ prev[i]);
        std::memcpy(prev, next_prev, 16);
    }
}

void Aes128XtsEncryptSector(std::span<uint8_t> sector, uint64_t sector_num, const uint8_t data_key[16], const uint8_t tweak_key[16]) {
    Aes128Schedule data_sched(data_key);
    Aes128Schedule tweak_sched(tweak_key);
    XtsTransformSector(sector, sector_num, data_sched, tweak_sched, true);
}

void Aes128XtsDecryptSector(std::span<uint8_t> sector, uint64_t sector_num, const uint8_t data_key[16], const uint8_t tweak_key[16]) {
    Aes128Schedule data_sched(data_key);
    Aes128Schedule tweak_sched(tweak_key);
    XtsTransformSector(sector, sector_num, data_sched, tweak_sched, false);
}

std::array<uint8_t, 256> Rsa2048PublicEncryptPkcs1(std::span<const uint8_t> msg, const uint8_t modulus_be[256]) {
    std::array<uint8_t, 256> padded{};
    if (msg.size() > 245) return padded;
    padded[0] = 0x00;
    padded[1] = 0x02;
    const size_t ps_end = 256 - msg.size() - 1;
    // Deterministic non-zero padding derived from SHA-256(modulus || msg) matching LibOrbisPkg layout.
    std::vector<uint8_t> seed_in(256 + msg.size());
    std::memcpy(seed_in.data(), modulus_be, 256);
    if (!msg.empty()) std::memcpy(seed_in.data() + 256, msg.data(), msg.size());
    auto rnd = Sha256(seed_in);
    size_t k = 2;
    while (k < ps_end) {
        for (uint8_t b : rnd) {
            if (k >= ps_end) break;
            if (b != 0) padded[k++] = b;
        }
        rnd = Sha256(rnd);
    }
    padded[ps_end] = 0x00;
    if (!msg.empty()) {
        std::memcpy(padded.data() + ps_end + 1, msg.data(), msg.size());
    }

    uint8_t exp_be[256]{};
    exp_be[253] = 0x01;
    exp_be[255] = 0x01; // 65537
    return Rsa2048ModExp(padded.data(), exp_be, modulus_be);
}

bool Rsa2048PrivateDecryptPkcs1(const uint8_t ciphertext_be[256],
                                const uint8_t modulus_be[256],
                                const uint8_t priv_exp_be[256],
                                std::vector<uint8_t>& out_msg) {
    const auto plain = Rsa2048ModExp(ciphertext_be, priv_exp_be, modulus_be);
    if (plain[0] == 0x00 && plain[1] == 0x02) {
        size_t sep = 2;
        while (sep < 256 && plain[sep] != 0x00) {
            ++sep;
        }
        if (sep >= 10 && sep < 256) {
            out_msg.assign(plain.begin() + static_cast<std::ptrdiff_t>(sep + 1), plain.end());
            return true;
        }
    }
    // Raw 32-byte tail fallback for non-PKCS#1 raw-padded EEKPFS blocks.
    out_msg.assign(plain.end() - 32, plain.end());
    return true;
}

const uint8_t (&PkgDerivedKey3Modulus())[256] {
    return kPkgDerivedKey3Modulus;
}

const uint8_t (&FakeKeysetModulus())[256] {
    return kFakeKeysetModulus;
}

std::array<uint8_t, 32> ComputePkgPasscodeKey(std::string_view content_id, std::string_view passcode, uint32_t index) {
    uint8_t idx_be[4];
    WriteBE32(idx_be, index);
    const auto h_idx = Sha256(idx_be);

    uint8_t cid_padded[48]{};
    const size_t copy_cid = std::min<size_t>(content_id.size(), 36);
    std::memcpy(cid_padded, content_id.data(), copy_cid);
    const auto h_cid = Sha256(cid_padded);

    uint8_t buf[96]{};
    std::memcpy(buf + 0, h_idx.data(), 32);
    std::memcpy(buf + 32, h_cid.data(), 32);
    const size_t copy_pass = std::min<size_t>(passcode.size(), 32);
    std::memcpy(buf + 64, passcode.data(), copy_pass);
    return Sha256(buf);
}

void PfsGenEncKey(std::span<const uint8_t, 32> ekpfs,
                  std::span<const uint8_t, 16> seed,
                  bool new_crypt,
                  uint8_t out_tweak_key[16],
                  uint8_t out_data_key[16]) {
    std::array<uint8_t, 32> effective_key{};
    if (new_crypt) {
        effective_key = HmacSha256(ekpfs, seed);
    } else {
        std::memcpy(effective_key.data(), ekpfs.data(), 32);
    }

    uint8_t d[20]{};
    WriteLE32(d, 1u);
    std::memcpy(d + 4, seed.data(), 16);
    const auto enc_key = HmacSha256(effective_key, d);
    std::memcpy(out_tweak_key, enc_key.data() + 0, 16);
    std::memcpy(out_data_key, enc_key.data() + 16, 16);
}

} // namespace pkg_detail

// ============================================================================
// Top-level PS4 fPKG Extraction Pipeline
// ============================================================================

bool ExtractPs4Pkg(const std::filesystem::path& pkg_path,
                   const std::filesystem::path& dest_dir,
                   const PkgExtractProgressFn& on_progress,
                   std::string& out_error,
                   const std::atomic<bool>* cancel,
                   const PkgExtractIo* custom_io) {
    out_error.clear();
    auto open_fn = (custom_io && custom_io->open_file) ? custom_io->open_file : &DefaultOpenFile;
    auto mkdir_fn = (custom_io && custom_io->create_directories) ? custom_io->create_directories : &DefaultCreateDirs;

    std::FILE* pkg_raw = open_fn(pkg_path, "rb");
    if (!pkg_raw) {
        out_error = "Cannot open PKG file";
        return false;
    }
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> pkg_guard(pkg_raw, &std::fclose);

    // 1. Read and validate PKG CNT header (0x5A0 bytes).
    uint8_t hdr[0x5A0]{};
    if (std::fread(hdr, 1, sizeof(hdr), pkg_raw) != sizeof(hdr)) {
        out_error = "PKG file is truncated (smaller than CNT header)";
        return false;
    }
    if (hdr[0] != 0x7Fu || hdr[1] != 'C' || hdr[2] != 'N' || hdr[3] != 'T') {
        out_error = "Invalid PS4 PKG magic (expected 0x7F 'CNT')";
        return false;
    }

    const uint32_t entry_count = ReadBE32(hdr + 0x10);
    const uint32_t entry_table_offset = ReadBE32(hdr + 0x18);
    const uint64_t pfs_flags = ReadBE64(hdr + 0x408);
    const uint64_t pfs_image_offset = ReadBE64(hdr + 0x410);
    const uint64_t pfs_image_size = ReadBE64(hdr + 0x418);

    std::string content_id(reinterpret_cast<const char*>(hdr + 0x40), 36);
    if (const size_t nul = content_id.find('\0'); nul != std::string::npos) {
        content_id.resize(nul);
    }

    if (entry_count == 0 || entry_count > 16384 || pfs_image_offset == 0 || pfs_image_size < 0x1000) {
        out_error = "Invalid PKG header table/PFS bounds";
        return false;
    }

    // 2. Read PKG entry table (32 bytes per MetaEntry).
    struct PkgMetaEntry {
        uint32_t id = 0;
        uint32_t name_offset = 0;
        uint32_t flags1 = 0;
        uint32_t flags2 = 0;
        uint32_t data_offset = 0;
        uint32_t data_size = 0;
        std::array<uint8_t, 32> raw_bytes{};
    };

    if (Seek64(pkg_raw, entry_table_offset) != 0) {
        out_error = "Failed seeking to PKG entry table";
        return false;
    }
    std::vector<uint8_t> table_raw(size_t(entry_count) * 32u);
    if (std::fread(table_raw.data(), 1, table_raw.size(), pkg_raw) != table_raw.size()) {
        out_error = "Failed reading PKG entry table";
        return false;
    }

    const PkgMetaEntry* entry_keys_meta = nullptr;
    const PkgMetaEntry* image_key_meta = nullptr;
    std::vector<PkgMetaEntry> metas(entry_count);
    for (uint32_t i = 0; i < entry_count; ++i) {
        const uint8_t* p = table_raw.data() + size_t(i) * 32u;
        PkgMetaEntry& m = metas[i];
        m.id = ReadBE32(p + 0x00);
        m.name_offset = ReadBE32(p + 0x04);
        m.flags1 = ReadBE32(p + 0x08);
        m.flags2 = ReadBE32(p + 0x0C);
        m.data_offset = ReadBE32(p + 0x10);
        m.data_size = ReadBE32(p + 0x14);
        std::memcpy(m.raw_bytes.data(), p, 32);

        if (m.id == 0x00000010u) entry_keys_meta = &m; // ENTRY_KEYS
        if (m.id == 0x00000020u) image_key_meta = &m;  // IMAGE_KEY
    }

    // 3. Derive 32-byte EKPFS from ENTRY_KEYS + IMAGE_KEY (or all-zero fPKG passcode fallback).
    std::array<uint8_t, 32> ekpfs{};
    bool have_ekpfs = false;
    std::array<uint8_t, 32> dk1_digest{};
    bool have_dk1_digest = false;

    if (entry_keys_meta && entry_keys_meta->data_size >= 32 + 7 * 32 + 4 * 256) {
        std::vector<uint8_t> ek_buf(entry_keys_meta->data_size);
        if (Seek64(pkg_raw, entry_keys_meta->data_offset) == 0 &&
            std::fread(ek_buf.data(), 1, ek_buf.size(), pkg_raw) == ek_buf.size()) {
            std::memcpy(dk1_digest.data(), ek_buf.data() + 32 + 1 * 32, 32);
            have_dk1_digest = true;

            if (image_key_meta && image_key_meta->data_size == 256) {
                const uint8_t* enc_dk3 = ek_buf.data() + 32 + 7 * 32 + 3 * 256;
                std::vector<uint8_t> dk3;
                if (pkg_detail::Rsa2048PrivateDecryptPkcs1(enc_dk3, kPkgDerivedKey3Modulus, kPkgDerivedKey3PrivExp, dk3) &&
                    dk3.size() == 32) {
                    std::array<uint8_t, 64> iv_key_in{};
                    std::memcpy(iv_key_in.data(), image_key_meta->raw_bytes.data(), 32);
                    std::memcpy(iv_key_in.data() + 32, dk3.data(), 32);
                    const auto iv_key = pkg_detail::Sha256(iv_key_in);

                    std::array<uint8_t, 256> image_key_enc{};
                    if (Seek64(pkg_raw, image_key_meta->data_offset) == 0 &&
                        std::fread(image_key_enc.data(), 1, 256, pkg_raw) == 256) {
                        std::array<uint8_t, 256> image_key_dec{};
                        pkg_detail::Aes128CbcDecrypt(image_key_enc, image_key_dec.data(),
                                                     iv_key.data() + 16, iv_key.data() + 0);

                        std::vector<uint8_t> ekpfs_vec;
                        if (pkg_detail::Rsa2048PrivateDecryptPkcs1(image_key_dec.data(), kFakeKeysetModulus,
                                                                   kFakeKeysetPrivExp, ekpfs_vec) &&
                            ekpfs_vec.size() == 32) {
                            std::memcpy(ekpfs.data(), ekpfs_vec.data(), 32);
                            have_ekpfs = !have_dk1_digest || VerifyDerivedKey(ekpfs, dk1_digest.data());
                        }
                    }
                }
            }
        }
    }

    if (!have_ekpfs && content_id.size() == 36) {
        const auto zero_pass_ekpfs =
            pkg_detail::ComputePkgPasscodeKey(content_id, "00000000000000000000000000000000", 1u);
        if (!have_dk1_digest || VerifyDerivedKey(zero_pass_ekpfs, dk1_digest.data())) {
            ekpfs = zero_pass_ekpfs;
            have_ekpfs = true;
        }
    }

    if (!have_ekpfs) {
        out_error = "Cannot decrypt PKG EKPFS key: retail PSN-encrypted PKGs are unsupported; provide a dumped Fake PKG (fPKG)";
        return false;
    }

    // 4. Open outer AES-128-XTS PFS image and locate uroot/pfs_image.dat.
    SubFileReader outer_raw(pkg_raw, pfs_image_offset, pfs_image_size);
    PfsVolume outer_pfs;
    if (!outer_pfs.Open(&outer_raw, pfs_flags, ekpfs.data(), out_error)) {
        return false;
    }

    std::vector<PfsFileEntry> outer_files;
    if (!outer_pfs.CollectAllFiles(outer_files, out_error)) {
        return false;
    }

    const PfsFileEntry* pfs_image_dat = nullptr;
    for (const PfsFileEntry& f : outer_files) {
        if (f.rel_path == "pfs_image.dat") {
            pfs_image_dat = &f;
            break;
        }
    }

    // 5. Open inner PFS (either nested inside pfs_image.dat / PFSC, or directly in outer uroot).
    std::unique_ptr<IByteReader> inner_stream;
    PfsVolume inner_pfs;
    std::vector<PfsFileEntry> game_files;

    if (pfs_image_dat) {
        inner_stream = outer_pfs.OpenFileReader(*pfs_image_dat, true, out_error);
        if (!inner_stream) {
            return false;
        }
        if (!inner_pfs.Open(inner_stream.get(), 0, nullptr, out_error)) {
            return false;
        }
        if (!inner_pfs.CollectAllFiles(game_files, out_error)) {
            return false;
        }
    } else {
        game_files = std::move(outer_files);
    }

    PfsVolume& source_volume = pfs_image_dat ? inner_pfs : outer_pfs;

    uint64_t total_bytes = 0;
    uint64_t extractable_files = 0;
    for (const PfsFileEntry& f : game_files) {
        if (ShouldSkipExtractedFile(f.rel_path)) continue;
        total_bytes += f.size;
        ++extractable_files;
    }

    if (!mkdir_fn(dest_dir)) {
        out_error = "Cannot create destination directory";
        return false;
    }

    // Also extract unencrypted sce_sys metadata images (pic1.png / icon0.png / param.sfo) from PKG entries if present.
    struct SceSysEntry {
        uint32_t id;
        const char* rel;
    };
    static constexpr SceSysEntry kSceSysEntries[] = {
        {0x00001000u, "sce_sys/param.sfo"},
        {0x00001006u, "sce_sys/pic1.png"},
        {0x00001200u, "sce_sys/icon0.png"},
        {0x00001220u, "sce_sys/pic0.png"},
    };
    for (const SceSysEntry& se : kSceSysEntries) {
        for (const PkgMetaEntry& m : metas) {
            const bool encrypted = (m.flags1 & 0x80000000u) != 0;
            if (m.id == se.id && !encrypted && m.data_size > 0 && m.data_size <= (32u << 20)) {
                const std::filesystem::path out_path = dest_dir / se.rel;
                if (out_path.has_parent_path()) mkdir_fn(out_path.parent_path());
                std::vector<uint8_t> buf(m.data_size);
                if (Seek64(pkg_raw, m.data_offset) == 0 &&
                    std::fread(buf.data(), 1, buf.size(), pkg_raw) == buf.size()) {
                    if (std::FILE* out_f = open_fn(out_path, "wb")) {
                        std::fwrite(buf.data(), 1, buf.size(), out_f);
                        std::fclose(out_f);
                    }
                }
                break;
            }
        }
    }

    // 6. Stream every game file from inner uroot to dest_dir in 256 KB chunks.
    constexpr size_t kCopyChunk = 256u * 1024u;
    std::vector<uint8_t> copy_buf(kCopyChunk);
    uint64_t written_bytes = 0;
    uint64_t written_files = 0;

    for (const PfsFileEntry& f : game_files) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            out_error = "Extraction cancelled";
            return false;
        }
        if (ShouldSkipExtractedFile(f.rel_path)) {
            continue;
        }

        if (on_progress) {
            on_progress(PkgExtractProgress{
                f.rel_path, written_files, extractable_files, written_bytes, total_bytes});
        }

        std::filesystem::path rel_fs(f.rel_path);
        bool unsafe_path = rel_fs.is_absolute();
        for (const auto& part : rel_fs) {
            if (part == "..") {
                unsafe_path = true;
                break;
            }
        }
        if (unsafe_path) continue;

        const std::filesystem::path target_path = dest_dir / rel_fs;
        if (target_path.has_parent_path() && !mkdir_fn(target_path.parent_path())) {
            out_error = "Cannot create directory for " + f.rel_path;
            return false;
        }

        std::unique_ptr<IByteReader> file_reader = source_volume.OpenFileReader(f, true, out_error);
        if (!file_reader) {
            return false;
        }

        std::FILE* out_f = open_fn(target_path, "wb");
        if (!out_f) {
            out_error = "Cannot open output file for writing: " + f.rel_path;
            return false;
        }
        std::unique_ptr<std::FILE, int (*)(std::FILE*)> out_guard(out_f, &std::fclose);

        uint64_t pos = 0;
        while (pos < f.size) {
            if (cancel && cancel->load(std::memory_order_acquire)) {
                out_error = "Extraction cancelled";
                return false;
            }
            const size_t chunk = static_cast<size_t>(std::min<uint64_t>(f.size - pos, copy_buf.size()));
            if (!file_reader->Read(pos, copy_buf.data(), chunk)) {
                out_error = "Read error while extracting " + f.rel_path;
                return false;
            }
            if (std::fwrite(copy_buf.data(), 1, chunk, out_f) != chunk) {
                out_error = "Disk write error while extracting " + f.rel_path;
                return false;
            }
            pos += chunk;
            written_bytes += chunk;
            if (on_progress && (pos == f.size || (pos & ((4ull << 20) - 1)) == 0)) {
                on_progress(PkgExtractProgress{
                    f.rel_path, written_files, extractable_files, written_bytes, total_bytes});
            }
        }
        ++written_files;
    }

    if (on_progress) {
        on_progress(PkgExtractProgress{"Complete", written_files, extractable_files, written_bytes, total_bytes});
    }
    return true;
}

} // namespace pt::uwp
