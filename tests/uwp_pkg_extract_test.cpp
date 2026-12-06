#include "uwp_pkg_extract.h"

#include <zlib.h>

#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

void WriteLE16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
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
void WriteBE32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}
void WriteBE64(uint8_t* p, uint64_t v) {
    WriteBE32(p, static_cast<uint32_t>(v >> 32));
    WriteBE32(p + 4, static_cast<uint32_t>(v));
}

size_t AppendDirent(uint8_t* dst, uint32_t ino, int32_t type, std::string_view name) {
    const size_t raw_len = 17 + name.size();
    const size_t ent_size = (raw_len + 7u) & ~size_t(7u);
    std::memset(dst, 0, ent_size);
    WriteLE32(dst + 0, ino);
    WriteLE32(dst + 4, static_cast<uint32_t>(type));
    WriteLE32(dst + 8, static_cast<uint32_t>(name.size()));
    WriteLE32(dst + 12, static_cast<uint32_t>(ent_size));
    std::memcpy(dst + 16, name.data(), name.size());
    return ent_size;
}

void WriteDinodeD32(uint8_t* p, uint16_t mode, uint32_t flags, uint64_t size, uint64_t size_comp, uint32_t blocks, int32_t start_block) {
    std::memset(p, 0, 0xA8);
    WriteLE16(p + 0x00, mode);
    WriteLE16(p + 0x02, 1);
    WriteLE32(p + 0x04, flags);
    WriteLE64(p + 0x08, size);
    WriteLE64(p + 0x10, size_comp);
    WriteLE32(p + 0x58, blocks);
    WriteLE32(p + 0x5C + 0, static_cast<uint32_t>(start_block));
    for (int i = 1; i < 12; ++i) {
        WriteLE32(p + 0x5C + i * 4, 0xFFFFFFFFu);
    }
}

void WriteDinodeS32(uint8_t* p, uint16_t mode, uint32_t flags, uint64_t size, uint64_t size_comp, uint32_t blocks, int32_t start_block) {
    std::memset(p, 0, 0x2C8);
    WriteLE16(p + 0x00, mode);
    WriteLE16(p + 0x02, 1);
    WriteLE32(p + 0x04, flags);
    WriteLE64(p + 0x08, size);
    WriteLE64(p + 0x10, size_comp);
    WriteLE32(p + 0x58, blocks);
    WriteLE32(p + 0x5C + 32, static_cast<uint32_t>(start_block));
    for (int i = 1; i < 12; ++i) {
        WriteLE32(p + 0x5C + i * 36 + 32, 0xFFFFFFFFu);
    }
}

// Builds a minimal inner unsigned PFS image (DinodeD32) with:
//   inode 0: super-root -> uroot (inode 1)
//   inode 1: uroot -> chunk1.psarc (2), texture.qar (3), eboot.bin (4), sce_module (5)
//   inode 5: sce_module -> libc.prx (6)
std::vector<uint8_t> BuildInnerPfsImage(const std::vector<uint8_t>& chunk1_data,
                                        const std::vector<uint8_t>& tex_data) {
    constexpr uint32_t kBlock = 0x10000;
    const uint32_t chunk_blocks = static_cast<uint32_t>((chunk1_data.size() + kBlock - 1) / kBlock);
    const uint32_t tex_blocks = static_cast<uint32_t>((tex_data.size() + kBlock - 1) / kBlock);
    // Blocks:
    // 0: superblock
    // 1: dinodes (7 inodes)
    // 2: root dir
    // 3: uroot dir
    // 4: sce_module dir
    // 5 .. 5+chunk_blocks-1: chunk1.psarc
    // next .. +tex_blocks-1: texture.qar
    // next: eboot.bin
    // next: libc.prx
    const uint32_t b_chunk = 5;
    const uint32_t b_tex = b_chunk + chunk_blocks;
    const uint32_t b_eboot = b_tex + tex_blocks;
    const uint32_t b_prx = b_eboot + 1;
    const uint32_t total_blocks = b_prx + 1;

    std::vector<uint8_t> img(size_t(total_blocks) * kBlock, 0);

    // Superblock
    WriteLE64(img.data() + 0x00, 1);
    WriteLE64(img.data() + 0x08, 20130315);
    WriteLE16(img.data() + 0x1C, 0x8); // UnknownFlagAlwaysSet (unsigned, unencrypted)
    WriteLE32(img.data() + 0x20, kBlock);
    WriteLE64(img.data() + 0x28, 1);
    WriteLE64(img.data() + 0x30, 7); // DinodeCount
    WriteLE64(img.data() + 0x38, total_blocks);
    WriteLE64(img.data() + 0x40, 1); // DinodeBlockCount

    // Dinodes in block 1
    uint8_t* ino_base = img.data() + kBlock;
    WriteDinodeD32(ino_base + 0 * 0xA8, 16384, 0, kBlock, kBlock, 1, 2);
    WriteDinodeD32(ino_base + 1 * 0xA8, 16384, 0, kBlock, kBlock, 1, 3);
    WriteDinodeD32(ino_base + 2 * 0xA8, 32768, 0, chunk1_data.size(), chunk1_data.size(), chunk_blocks, static_cast<int32_t>(b_chunk));
    WriteDinodeD32(ino_base + 3 * 0xA8, 32768, 0, tex_data.size(), tex_data.size(), tex_blocks, static_cast<int32_t>(b_tex));
    WriteDinodeD32(ino_base + 4 * 0xA8, 32768, 0, 16, 16, 1, static_cast<int32_t>(b_eboot));
    WriteDinodeD32(ino_base + 5 * 0xA8, 16384, 0, kBlock, kBlock, 1, 4);
    WriteDinodeD32(ino_base + 6 * 0xA8, 32768, 0, 12, 12, 1, static_cast<int32_t>(b_prx));

    // Block 2: super-root dirents
    {
        uint8_t* d = img.data() + 2 * kBlock;
        size_t off = 0;
        off += AppendDirent(d + off, 0, 4, ".");
        off += AppendDirent(d + off, 0, 5, "..");
        off += AppendDirent(d + off, 1, 3, "uroot");
        (void)off;
    }

    // Block 3: uroot dirents
    {
        uint8_t* d = img.data() + 3 * kBlock;
        size_t off = 0;
        off += AppendDirent(d + off, 1, 4, ".");
        off += AppendDirent(d + off, 0, 5, "..");
        off += AppendDirent(d + off, 2, 2, "chunk1.psarc");
        off += AppendDirent(d + off, 3, 2, "texture.qar");
        off += AppendDirent(d + off, 4, 2, "eboot.bin");
        off += AppendDirent(d + off, 5, 3, "sce_module");
        (void)off;
    }

    // Block 4: sce_module dirents
    {
        uint8_t* d = img.data() + 4 * kBlock;
        size_t off = 0;
        off += AppendDirent(d + off, 5, 4, ".");
        off += AppendDirent(d + off, 1, 5, "..");
        off += AppendDirent(d + off, 6, 2, "libc.prx");
        (void)off;
    }

    std::memcpy(img.data() + size_t(b_chunk) * kBlock, chunk1_data.data(), chunk1_data.size());
    std::memcpy(img.data() + size_t(b_tex) * kBlock, tex_data.data(), tex_data.size());
    std::memcpy(img.data() + size_t(b_eboot) * kBlock, "PS4_SELF_EBOOT!", 16);
    std::memcpy(img.data() + size_t(b_prx) * kBlock, "PS4_LIBC_PRX", 12);
    return img;
}

// Wraps an uncompressed inner PFS image in a PFSC (zlib 64 KB blocks) container.
std::vector<uint8_t> BuildPfscContainer(const std::vector<uint8_t>& raw_pfs) {
    constexpr uint32_t kBlock = 0x10000;
    const size_t num_blocks = raw_pfs.size() / kBlock;
    const uint64_t map_offset = 0x30;
    const uint64_t data_start = (map_offset + (num_blocks + 1) * 8 + 0xFFFu) & ~uint64_t(0xFFFu);

    std::vector<uint8_t> out(static_cast<size_t>(data_start), 0);
    WriteLE32(out.data() + 0x00, 0x43534650u); // "PFSC"
    WriteLE32(out.data() + 0x04, 0);
    WriteLE32(out.data() + 0x08, 6);
    WriteLE32(out.data() + 0x0C, kBlock);
    WriteLE64(out.data() + 0x10, kBlock);
    WriteLE64(out.data() + 0x18, map_offset);
    WriteLE64(out.data() + 0x20, data_start);
    WriteLE64(out.data() + 0x28, raw_pfs.size());

    std::vector<uint64_t> offsets(num_blocks + 1);
    for (size_t i = 0; i < num_blocks; ++i) {
        offsets[i] = out.size();
        uLongf bound = compressBound(kBlock);
        std::vector<uint8_t> comp(bound);
        if (compress2(comp.data(), &bound, raw_pfs.data() + i * kBlock, kBlock, Z_BEST_SPEED) == Z_OK &&
            bound < kBlock) {
            out.insert(out.end(), comp.begin(), comp.begin() + bound);
        } else {
            out.insert(out.end(), raw_pfs.begin() + static_cast<std::ptrdiff_t>(i * kBlock),
                       raw_pfs.begin() + static_cast<std::ptrdiff_t>((i + 1) * kBlock));
        }
    }
    offsets[num_blocks] = out.size();
    for (size_t i = 0; i <= num_blocks; ++i) {
        WriteLE64(out.data() + map_offset + i * 8, offsets[i]);
    }
    return out;
}

// Builds an outer Signed + AES-128-XTS Encrypted PFS image (DinodeS32) containing uroot/pfs_image.dat.
std::vector<uint8_t> BuildOuterEncryptedPfs(const std::vector<uint8_t>& pfsc_data,
                                            uint64_t uncompressed_inner_size,
                                            std::span<const uint8_t, 32> ekpfs,
                                            std::span<const uint8_t, 16> seed) {
    constexpr uint32_t kBlock = 0x10000;
    const uint32_t pfsc_blocks = static_cast<uint32_t>((pfsc_data.size() + kBlock - 1) / kBlock);
    // Blocks:
    // 0: superblock (unencrypted)
    // 1: dinodes (3 DinodeS32 inodes)
    // 2: super-root dir
    // 3: uroot dir
    // 4 .. 4+pfsc_blocks-1: pfs_image.dat
    const uint32_t total_blocks = 4 + pfsc_blocks;
    std::vector<uint8_t> img(size_t(total_blocks) * kBlock, 0);

    WriteLE64(img.data() + 0x00, 1);
    WriteLE64(img.data() + 0x08, 20130315);
    WriteLE16(img.data() + 0x1C, 0x1 | 0x4 | 0x8); // Signed | Encrypted | UnknownFlagAlwaysSet
    WriteLE32(img.data() + 0x20, kBlock);
    WriteLE64(img.data() + 0x28, 1);
    WriteLE64(img.data() + 0x30, 3);
    WriteLE64(img.data() + 0x38, total_blocks);
    WriteLE64(img.data() + 0x40, 1);
    std::memcpy(img.data() + 0x370, seed.data(), 16);

    uint8_t* ino_base = img.data() + kBlock;
    WriteDinodeS32(ino_base + 0 * 0x2C8, 16384, 0, kBlock, kBlock, 1, 2);
    WriteDinodeS32(ino_base + 1 * 0x2C8, 16384, 0, kBlock, kBlock, 1, 3);
    WriteDinodeS32(ino_base + 2 * 0x2C8, 32768, 0x1, uncompressed_inner_size, pfsc_data.size(), pfsc_blocks, 4);

    {
        uint8_t* d = img.data() + 2 * kBlock;
        size_t off = 0;
        off += AppendDirent(d + off, 0, 4, ".");
        off += AppendDirent(d + off, 0, 5, "..");
        off += AppendDirent(d + off, 1, 3, "uroot");
        (void)off;
    }
    {
        uint8_t* d = img.data() + 3 * kBlock;
        size_t off = 0;
        off += AppendDirent(d + off, 1, 4, ".");
        off += AppendDirent(d + off, 0, 5, "..");
        off += AppendDirent(d + off, 2, 2, "pfs_image.dat");
        (void)off;
    }
    std::memcpy(img.data() + 4 * kBlock, pfsc_data.data(), pfsc_data.size());

    // Encrypt all XTS 0x1000 sectors starting at sector 16 (offset 0x10000).
    uint8_t tweak_key[16]{};
    uint8_t data_key[16]{};
    pt::uwp::pkg_detail::PfsGenEncKey(ekpfs, seed, false, tweak_key, data_key);

    const size_t total_sectors = img.size() / 0x1000u;
    for (size_t sec = kBlock / 0x1000u; sec < total_sectors; ++sec) {
        pt::uwp::pkg_detail::Aes128XtsEncryptSector(
            std::span<uint8_t>(img.data() + sec * 0x1000u, 0x1000u),
            sec, data_key, tweak_key);
    }
    return img;
}

} // namespace

int main() {
    using namespace pt::uwp;

    // 1. Verify FIPS 180-4 SHA-256 ("abc")
    {
        const uint8_t abc[3] = {'a', 'b', 'c'};
        const auto h = pkg_detail::Sha256(abc);
        const uint8_t expected[32] = {
            0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
            0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad,
        };
        assert(std::memcmp(h.data(), expected, 32) == 0);
    }

    // 2. Verify FIPS 197 AES-128 block encrypt/decrypt vector
    {
        const uint8_t key[16] = {
            0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
        const uint8_t pt_blk[16] = {
            0x32,0x43,0xf6,0xa8,0x88,0x5a,0x30,0x8d,0x31,0x31,0x98,0xa2,0xe0,0x37,0x07,0x34};
        const uint8_t expected_ct[16] = {
            0x39,0x25,0x84,0x1d,0x02,0xdc,0x09,0xfb,0xdc,0x11,0x85,0x97,0x19,0x6a,0x0b,0x32};
        uint8_t ct[16]{}, rt[16]{};
        pkg_detail::Aes128EncryptBlock(pt_blk, ct, key);
        assert(std::memcmp(ct, expected_ct, 16) == 0);
        pkg_detail::Aes128DecryptBlock(ct, rt, key);
        assert(std::memcmp(rt, pt_blk, 16) == 0);
    }

    // 3. End-to-end encrypted PS4 fPKG synthesis & extraction test
    const std::string content_id = "UP0101-CUSA01127_00-INTERACTIVE00001";
    const std::string passcode = "CustomNonZeroPasscodeForTest1234"; // proves full RSA-2048 path works even with non-zero passcode!
    const auto dk1_ekpfs = pkg_detail::ComputePkgPasscodeKey(content_id, passcode, 1u);
    const auto dk3 = pkg_detail::ComputePkgPasscodeKey(content_id, passcode, 3u);

    std::vector<uint8_t> chunk1_payload(150000);
    for (size_t i = 0; i < chunk1_payload.size(); ++i) {
        chunk1_payload[i] = static_cast<uint8_t>((i * 131u + 17u) & 0xFFu);
    }
    std::vector<uint8_t> tex_payload(70000);
    for (size_t i = 0; i < tex_payload.size(); ++i) {
        tex_payload[i] = static_cast<uint8_t>((i * 73u + 9u) & 0xFFu);
    }
    const std::vector<uint8_t> pic1_payload = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3, 4};

    const auto inner_pfs = BuildInnerPfsImage(chunk1_payload, tex_payload);
    const auto pfsc = BuildPfscContainer(inner_pfs);

    std::array<uint8_t, 16> pfs_seed{};
    for (size_t i = 0; i < 16; ++i) pfs_seed[i] = static_cast<uint8_t>(0xA0u + i);
    const auto outer_pfs = BuildOuterEncryptedPfs(pfsc, inner_pfs.size(), dk1_ekpfs, pfs_seed);

    // Assemble PKG layout:
    // 0x0000..0x059F: CNT Header
    // 0x1000..0x105F: 3 MetaEntries (ENTRY_KEYS=0x10, IMAGE_KEY=0x20, PIC1_PNG=0x1006)
    // 0x2000..0x27FF: ENTRY_KEYS (2048 bytes)
    // 0x2800..0x28FF: IMAGE_KEY (256 bytes, AES-128-CBC encrypted RSA-2048 FakeKeyset block)
    // 0x2900..0x290B: PIC1_PNG
    // 0x10000..     : Outer PFS image
    const uint32_t table_off = 0x1000;
    const uint32_t entry_keys_off = 0x2000;
    const uint32_t image_key_off = 0x2800;
    const uint32_t pic1_off = 0x2900;
    const uint64_t pfs_off = 0x10000;

    std::vector<uint8_t> pkg(static_cast<size_t>(pfs_off) + outer_pfs.size(), 0);
    pkg[0] = 0x7F; pkg[1] = 'C'; pkg[2] = 'N'; pkg[3] = 'T';
    WriteBE32(pkg.data() + 0x10, 3); // entry_count
    WriteBE32(pkg.data() + 0x18, table_off);
    std::memcpy(pkg.data() + 0x40, content_id.data(), content_id.size());
    WriteBE64(pkg.data() + 0x408, 0x8000000000000000ULL);
    WriteBE64(pkg.data() + 0x410, pfs_off);
    WriteBE64(pkg.data() + 0x418, outer_pfs.size());

    // MetaEntry 0: ENTRY_KEYS
    uint8_t* m0 = pkg.data() + table_off + 0 * 32;
    WriteBE32(m0 + 0x00, 0x00000010u);
    WriteBE32(m0 + 0x10, entry_keys_off);
    WriteBE32(m0 + 0x14, 2048);

    // MetaEntry 1: IMAGE_KEY (encrypted with key index 3)
    uint8_t* m1 = pkg.data() + table_off + 1 * 32;
    WriteBE32(m1 + 0x00, 0x00000020u);
    WriteBE32(m1 + 0x08, 0x80000000u);
    WriteBE32(m1 + 0x0C, 3u << 12);
    WriteBE32(m1 + 0x10, image_key_off);
    WriteBE32(m1 + 0x14, 256);

    // MetaEntry 2: PIC1_PNG (unencrypted)
    uint8_t* m2 = pkg.data() + table_off + 2 * 32;
    WriteBE32(m2 + 0x00, 0x00001006u);
    WriteBE32(m2 + 0x10, pic1_off);
    WriteBE32(m2 + 0x14, static_cast<uint32_t>(pic1_payload.size()));

    // Populate ENTRY_KEYS: digest[1] = SHA256(ekpfs) ^ ekpfs, key[3] = RSA2048Encrypt(dk3, PkgDerivedKey3Modulus)
    uint8_t* ek_ptr = pkg.data() + entry_keys_off;
    const auto h_dk1 = pkg_detail::Sha256(dk1_ekpfs);
    for (size_t i = 0; i < 32; ++i) {
        ek_ptr[32 + 1 * 32 + i] = static_cast<uint8_t>(h_dk1[i] ^ dk1_ekpfs[i]);
    }
    const auto enc_dk3 = pkg_detail::Rsa2048PublicEncryptPkcs1(dk3, pkg_detail::PkgDerivedKey3Modulus());
    std::memcpy(ek_ptr + 32 + 7 * 32 + 3 * 256, enc_dk3.data(), 256);

    // Populate IMAGE_KEY: AES-128-CBC(SHA256(m1 || dk3), RSA2048Encrypt(ekpfs, FakeKeysetModulus))
    const auto rsa_ekpfs = pkg_detail::Rsa2048PublicEncryptPkcs1(dk1_ekpfs, pkg_detail::FakeKeysetModulus());
    std::array<uint8_t, 64> iv_key_in{};
    std::memcpy(iv_key_in.data(), m1, 32);
    std::memcpy(iv_key_in.data() + 32, dk3.data(), 32);
    const auto iv_key = pkg_detail::Sha256(iv_key_in);
    pkg_detail::Aes128CbcEncrypt(rsa_ekpfs, pkg.data() + image_key_off, iv_key.data() + 16, iv_key.data() + 0);

    // Populate PIC1_PNG & Outer PFS
    std::memcpy(pkg.data() + pic1_off, pic1_payload.data(), pic1_payload.size());
    std::memcpy(pkg.data() + pfs_off, outer_pfs.data(), outer_pfs.size());

    const std::filesystem::path tmp_root = std::filesystem::temp_directory_path() / "pt_xbox_uwp_pkg_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp_root, ec);
    std::filesystem::create_directories(tmp_root, ec);

    const std::filesystem::path pkg_file = tmp_root / "test.pkg";
    const std::filesystem::path out_dir = tmp_root / "extracted";
    {
        std::FILE* f = std::fopen(pkg_file.string().c_str(), "wb");
        assert(f != nullptr);
        assert(std::fwrite(pkg.data(), 1, pkg.size(), f) == pkg.size());
        std::fclose(f);
    }

    std::string err;
    uint64_t progress_calls = 0;
    const bool ok = ExtractPs4Pkg(
        pkg_file, out_dir,
        [&](const PkgExtractProgress&) { ++progress_calls; },
        err);
    if (!ok) {
        std::cerr << "ExtractPs4Pkg failed: " << err << "\n";
    }
    assert(ok);
    assert(progress_calls > 0);

    // Verify extracted files match byte-for-byte and PS4 executables were skipped!
    assert(std::filesystem::exists(out_dir / "chunk1.psarc"));
    assert(std::filesystem::exists(out_dir / "texture.qar"));
    assert(std::filesystem::exists(out_dir / "sce_sys" / "pic1.png"));
    assert(!std::filesystem::exists(out_dir / "eboot.bin"));
    assert(!std::filesystem::exists(out_dir / "sce_module" / "libc.prx"));

    auto read_all = [](const std::filesystem::path& p) {
        std::FILE* f = std::fopen(p.string().c_str(), "rb");
        assert(f != nullptr);
        std::fseek(f, 0, SEEK_END);
        const size_t sz = static_cast<size_t>(std::ftell(f));
        std::fseek(f, 0, SEEK_SET);
        std::vector<uint8_t> b(sz);
        if (sz > 0) assert(std::fread(b.data(), 1, sz, f) == sz);
        std::fclose(f);
        return b;
    };

    assert(read_all(out_dir / "chunk1.psarc") == chunk1_payload);
    assert(read_all(out_dir / "texture.qar") == tex_payload);
    assert(read_all(out_dir / "sce_sys" / "pic1.png") == pic1_payload);

    // Negative test: truncated/corrupt PKG fails cleanly without crashing
    {
        const std::filesystem::path bad_pkg = tmp_root / "bad.pkg";
        std::FILE* f = std::fopen(bad_pkg.string().c_str(), "wb");
        assert(f != nullptr);
        std::fwrite("BAD!", 1, 4, f);
        std::fclose(f);
        std::string bad_err;
        assert(!ExtractPs4Pkg(bad_pkg, tmp_root / "bad_out", nullptr, bad_err));
        assert(!bad_err.empty());
    }

    std::filesystem::remove_all(tmp_root, ec);
    std::cout << "uwp_pkg_extract_test: ALL TESTS PASSED\n";
    return 0;
}
