#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace pt::uwp {

struct PkgExtractProgress {
    std::string current_file;
    uint64_t files_extracted = 0;
    uint64_t files_total = 0;
    uint64_t bytes_written = 0;
    uint64_t bytes_total = 0;
};

using PkgExtractProgressFn = std::function<void(const PkgExtractProgress&)>;

struct PkgExtractIo {
    std::FILE* (*open_file)(const std::filesystem::path& path, const char* mode) = nullptr;
    bool (*create_directories)(const std::filesystem::path& path) = nullptr;
};

// Pure ISO C++20 + zlib PS4 Fake PKG (fPKG) extractor.
// Decrypts ENTRY_KEYS (RSA-2048 PkgDerivedKey3Keyset) -> IMAGE_KEY (AES-128-CBC + RSA-2048 FakeKeyset,
// with 00000000000000000000000000000000 passcode fallback) -> ekpfs -> PfsGenEncKey (HMAC-SHA256)
// -> outer PFS (AES-128-XTS, 0x1000 sectors) -> pfs_image.dat (PFSC 64 KB zlib blocks) -> inner PFS uroot
// -> dest_dir (skipping PS4 executables eboot.bin and sce_module/*).
bool ExtractPs4Pkg(const std::filesystem::path& pkg_path,
                   const std::filesystem::path& dest_dir,
                   const PkgExtractProgressFn& on_progress,
                   std::string& out_error,
                   const std::atomic<bool>* cancel = nullptr,
                   const PkgExtractIo* custom_io = nullptr);

// Exposed deterministic crypto & key primitives for host unit testing (tests/uwp_pkg_extract_test.cpp).
namespace pkg_detail {

std::array<uint8_t, 32> Sha256(std::span<const uint8_t> data);
std::array<uint8_t, 32> HmacSha256(std::span<const uint8_t> key, std::span<const uint8_t> data);

void Aes128EncryptBlock(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]);
void Aes128DecryptBlock(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]);
void Aes128CbcEncrypt(std::span<const uint8_t> in, uint8_t* out, const uint8_t key[16], const uint8_t iv[16]);
void Aes128CbcDecrypt(std::span<const uint8_t> in, uint8_t* out, const uint8_t key[16], const uint8_t iv[16]);
void Aes128XtsEncryptSector(std::span<uint8_t> sector, uint64_t sector_num, const uint8_t data_key[16], const uint8_t tweak_key[16]);
void Aes128XtsDecryptSector(std::span<uint8_t> sector, uint64_t sector_num, const uint8_t data_key[16], const uint8_t tweak_key[16]);

std::array<uint8_t, 256> Rsa2048PublicEncryptPkcs1(std::span<const uint8_t> msg, const uint8_t modulus_be[256]);
bool Rsa2048PrivateDecryptPkcs1(const uint8_t ciphertext_be[256],
                                const uint8_t modulus_be[256],
                                const uint8_t priv_exp_be[256],
                                std::vector<uint8_t>& out_msg);

const uint8_t (&PkgDerivedKey3Modulus())[256];
const uint8_t (&FakeKeysetModulus())[256];

std::array<uint8_t, 32> ComputePkgPasscodeKey(std::string_view content_id, std::string_view passcode, uint32_t index);
void PfsGenEncKey(std::span<const uint8_t, 32> ekpfs,
                  std::span<const uint8_t, 16> seed,
                  bool new_crypt,
                  uint8_t out_tweak_key[16],
                  uint8_t out_data_key[16]);

} // namespace pkg_detail

} // namespace pt::uwp
